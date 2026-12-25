#include "opencloud/identity.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#if defined(_WIN32)
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#define oc_open _open
#define oc_close _close
#define OC_OPEN_FLAGS (_O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY)
#define OC_PRIVATE_MODE (_S_IREAD | _S_IWRITE)
#define OC_PUBLIC_MODE (_S_IREAD | _S_IWRITE)
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#define oc_open open
#define oc_close close
#define OC_OPEN_FLAGS (O_WRONLY | O_CREAT | O_EXCL)
#define OC_PRIVATE_MODE 0600
#define OC_PUBLIC_MODE 0644
#endif

static int make_path(char *output, size_t size, const char *directory,
                     const char *filename)
{
    const size_t length = strlen(directory);
    const char *separator = (length > 0U &&
        (directory[length - 1U] == '/' || directory[length - 1U] == '\\')) ? "" : "/";
    const int written = snprintf(output, size, "%s%s%s", directory, separator, filename);
    return written > 0 && (size_t)written < size;
}

static int write_pem_file(const char *path, int mode, int (*writer)(BIO *, void *),
                          void *object)
{
    int fd;
    errno = 0;
    fd = oc_open(path, OC_OPEN_FLAGS, mode);
    BIO *bio;
    int ok;
    if (fd < 0) return 0;
    bio = BIO_new_fd(fd, BIO_NOCLOSE);
    if (bio == NULL) {
        (void)oc_close(fd);
        (void)remove(path);
        return 0;
    }
    ok = writer(bio, object) == 1 && BIO_flush(bio) == 1;
    BIO_free(bio);
    if (oc_close(fd) != 0) ok = 0;
    if (!ok) (void)remove(path);
    return ok;
}

static int write_private_key(BIO *bio, void *object)
{
    return PEM_write_bio_PrivateKey(bio, (EVP_PKEY *)object, NULL, NULL, 0, NULL, NULL);
}

static int write_certificate(BIO *bio, void *object)
{
    return PEM_write_bio_X509(bio, (X509 *)object);
}

static X509 *make_certificate(EVP_PKEY *key, const char *node_id)
{
    X509 *certificate = X509_new();
    X509_NAME *subject;
    X509V3_CTX extension_context;
    X509_EXTENSION *basic_constraints = NULL;
    X509_EXTENSION *key_usage = NULL;
    if (certificate == NULL) return NULL;
    if (X509_set_version(certificate, 2L) != 1 ||
        ASN1_INTEGER_set(X509_get_serialNumber(certificate), 1L) != 1 ||
        X509_gmtime_adj(X509_getm_notBefore(certificate), 0L) == NULL ||
        X509_gmtime_adj(X509_getm_notAfter(certificate), 315360000L) == NULL ||
        X509_set_pubkey(certificate, key) != 1) {
        X509_free(certificate);
        return NULL;
    }
    subject = X509_get_subject_name(certificate);
    X509V3_set_ctx(&extension_context, certificate, certificate, NULL, NULL, 0);
    basic_constraints = X509V3_EXT_conf_nid(NULL, &extension_context,
        NID_basic_constraints, "critical,CA:TRUE");
    key_usage = X509V3_EXT_conf_nid(NULL, &extension_context,
        NID_key_usage, "critical,digitalSignature,keyCertSign");
    if (basic_constraints == NULL || key_usage == NULL ||
        X509_add_ext(certificate, basic_constraints, -1) != 1 ||
        X509_add_ext(certificate, key_usage, -1) != 1 ||
        subject == NULL ||
        X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_ASC,
            (const unsigned char *)node_id, -1, -1, 0) != 1 ||
        X509_set_issuer_name(certificate, subject) != 1 ||
        X509_sign(certificate, key, NULL) <= 0) {
        X509_EXTENSION_free(basic_constraints);
        X509_EXTENSION_free(key_usage);
        X509_free(certificate);
        return NULL;
    }
    X509_EXTENSION_free(basic_constraints);
    X509_EXTENSION_free(key_usage);
    return certificate;
}

opencloud_identity_result opencloud_identity_create(
    const char *directory,
    const char *node_id
)
{
    EVP_PKEY_CTX *key_context = NULL;
    EVP_PKEY *key = NULL;
    X509 *certificate = NULL;
    char key_path[1024];
    char cert_path[1024];
    opencloud_identity_result result = OPENCLOUD_IDENTITY_ERROR_CRYPTO;
    size_t id_index;

    if (directory == NULL || directory[0] == '\0' ||
        node_id == NULL || node_id[0] == '\0' || strlen(node_id) > 63U) {
        return OPENCLOUD_IDENTITY_ERROR_ARGUMENT;
    }
    if (!make_path(key_path, sizeof(key_path), directory, "node-key.pem") ||
        !make_path(cert_path, sizeof(cert_path), directory, "node-cert.pem")) {
        return OPENCLOUD_IDENTITY_ERROR_ARGUMENT;
    }

    for (id_index = 0U; node_id[id_index] != '\0'; ++id_index) {
        const unsigned char ch = (unsigned char)node_id[id_index];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.')) {
            return OPENCLOUD_IDENTITY_ERROR_ARGUMENT;
        }
    }

    key_context = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, NULL);
    if (key_context == NULL || EVP_PKEY_keygen_init(key_context) <= 0 ||
        EVP_PKEY_keygen(key_context, &key) <= 0) goto cleanup;
    certificate = make_certificate(key, node_id);
    if (certificate == NULL) goto cleanup;

    if (!write_pem_file(key_path, OC_PRIVATE_MODE, write_private_key, key)) {
        result = (errno == EEXIST) ? OPENCLOUD_IDENTITY_ERROR_EXISTS : OPENCLOUD_IDENTITY_ERROR_IO;
        goto cleanup;
    }
    if (!write_pem_file(cert_path, OC_PUBLIC_MODE, write_certificate, certificate)) {
        (void)remove(key_path);
        result = OPENCLOUD_IDENTITY_ERROR_IO;
        goto cleanup;
    }
    result = OPENCLOUD_IDENTITY_OK;

cleanup:
    X509_free(certificate);
    EVP_PKEY_free(key);
    EVP_PKEY_CTX_free(key_context);
    return result;
}

opencloud_identity_result opencloud_identity_fingerprint(
    const char *directory,
    char *output,
    size_t output_size
)
{
    char key_path[1024];
    char cert_path[1024];
    FILE *key_file = NULL;
    FILE *cert_file = NULL;
    EVP_PKEY *key = NULL;
    X509 *certificate = NULL;
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_length = 0U;
    size_t i;
    static const char hex[] = "0123456789ABCDEF";
    opencloud_identity_result result = OPENCLOUD_IDENTITY_ERROR_INVALID;

    if (directory == NULL || output == NULL ||
        output_size < (size_t)(SHA256_DIGEST_LENGTH * 3)) {
        return OPENCLOUD_IDENTITY_ERROR_ARGUMENT;
    }
    if (!make_path(key_path, sizeof(key_path), directory, "node-key.pem") ||
        !make_path(cert_path, sizeof(cert_path), directory, "node-cert.pem")) {
        return OPENCLOUD_IDENTITY_ERROR_ARGUMENT;
    }
    key_file = fopen(key_path, "rb");
    cert_file = fopen(cert_path, "rb");
    if (key_file == NULL || cert_file == NULL) {
        result = OPENCLOUD_IDENTITY_ERROR_IO;
        goto cleanup;
    }
    key = PEM_read_PrivateKey(key_file, NULL, NULL, NULL);
    certificate = PEM_read_X509(cert_file, NULL, NULL, NULL);
    if (key == NULL || certificate == NULL ||
        X509_check_private_key(certificate, key) != 1 ||
        X509_digest(certificate, EVP_sha256(), digest, &digest_length) != 1 ||
        digest_length != SHA256_DIGEST_LENGTH) goto cleanup;

    for (i = 0U; i < (size_t)digest_length; ++i) {
        output[i * 3U] = hex[digest[i] >> 4];
        output[i * 3U + 1U] = hex[digest[i] & 0x0fU];
        output[i * 3U + 2U] = (i + 1U == (size_t)digest_length) ? '\0' : ':';
    }
    result = OPENCLOUD_IDENTITY_OK;

cleanup:
    if (key_file != NULL) (void)fclose(key_file);
    if (cert_file != NULL) (void)fclose(cert_file);
    EVP_PKEY_free(key);
    X509_free(certificate);
    return result;
}

const char *opencloud_identity_result_name(opencloud_identity_result result)
{
    switch (result) {
    case OPENCLOUD_IDENTITY_OK: return "ok";
    case OPENCLOUD_IDENTITY_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_IDENTITY_ERROR_EXISTS: return "identity already exists";
    case OPENCLOUD_IDENTITY_ERROR_IO: return "file I/O error";
    case OPENCLOUD_IDENTITY_ERROR_CRYPTO: return "cryptographic operation failed";
    case OPENCLOUD_IDENTITY_ERROR_INVALID: return "identity is invalid or key does not match certificate";
    default: return "unknown identity error";
    }
}
