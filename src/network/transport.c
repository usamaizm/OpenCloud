#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "opencloud/transport.h"
#include "opencloud/identity.h"

#include <limits.h>
#if !defined(_WIN32)
#include <pthread.h>
#include <signal.h>
#endif
#include <stdio.h>
#include <string.h>
#if !defined(_WIN32)
#include <sys/types.h>
#include <sys/socket.h>
#endif
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#if !defined(_WIN32)
static int sigpipe_block(sigset_t *previous_mask, int *was_pending)
{
    sigset_t blocked;
    sigset_t pending;
    if (sigemptyset(&blocked) != 0 || sigaddset(&blocked, SIGPIPE) != 0 ||
        pthread_sigmask(SIG_BLOCK, &blocked, previous_mask) != 0)
        return 0;
    if (sigpending(&pending) != 0) {
        (void)pthread_sigmask(SIG_SETMASK, previous_mask, NULL);
        return 0;
    }
    *was_pending = sigismember(&pending, SIGPIPE) == 1;
    return 1;
}

static void sigpipe_restore(const sigset_t *previous_mask, int was_pending,
                            int consume_new_signal)
{
    sigset_t blocked;
    sigset_t pending;
    if (consume_new_signal && !was_pending &&
        sigemptyset(&blocked) == 0 && sigaddset(&blocked, SIGPIPE) == 0 &&
        sigpending(&pending) == 0 && sigismember(&pending, SIGPIPE) == 1) {
        int received_signal = 0;
        (void)sigwait(&blocked, &received_signal);
    }
    (void)pthread_sigmask(SIG_SETMASK, previous_mask, NULL);
}

static int ssl_write_ex_without_sigpipe(SSL *session, const void *data,
                                        size_t length, size_t *written)
{
    sigset_t previous_mask;
    int was_pending = 0;
    int result;
    if (!sigpipe_block(&previous_mask, &was_pending)) return 0;
    result = SSL_write_ex(session, data, length, written);
    sigpipe_restore(&previous_mask, was_pending, result != 1);
    return result;
}

static int ssl_shutdown_without_sigpipe(SSL *session)
{
    sigset_t previous_mask;
    int was_pending = 0;
    int result;
    if (!sigpipe_block(&previous_mask, &was_pending)) return -1;
    result = SSL_shutdown(session);
    sigpipe_restore(&previous_mask, was_pending, result < 0);
    return result;
}
#endif

static int make_identity_path(char *output, size_t capacity,
                              const char *directory, const char *filename)
{
    const size_t length = strlen(directory);
    const char *separator = (length > 0U &&
        (directory[length - 1U] == '/' || directory[length - 1U] == '\\')) ? "" : "/";
    const int written = snprintf(output, capacity, "%s%s%s", directory, separator, filename);
    return written > 0 && (size_t)written < capacity;
}

static int fingerprint_format(X509 *certificate, char *actual, size_t capacity)
{
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int length = 0U;
    static const char hex[] = "0123456789ABCDEF";
    size_t i;

    if (certificate == NULL || actual == NULL ||
        capacity < OPENCLOUD_IDENTITY_FINGERPRINT_MAX ||
        X509_digest(certificate, EVP_sha256(), digest, &length) != 1 ||
        length != 32U) return 0;
    for (i = 0U; i < (size_t)length; ++i) {
        actual[i * 3U] = hex[digest[i] >> 4];
        actual[i * 3U + 1U] = hex[digest[i] & 0x0fU];
        actual[i * 3U + 2U] = (i + 1U == (size_t)length) ? '\0' : ':';
    }
    return 1;
}

static int fingerprint_matches(X509 *certificate, const char *expected)
{
    char actual[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    return expected != NULL &&
        fingerprint_format(certificate, actual, sizeof(actual)) &&
        strcmp(actual, expected) == 0;
}

static opencloud_transport_result channel_handshake(
    opencloud_tls_channel *channel,
    intptr_t socket_handle,
    const char *identity_directory,
    const char *trusted_peer_certificate,
    const char *expected_peer_fingerprint,
    char *authenticated_fingerprint,
    size_t fingerprint_capacity,
    int server
)
{
    SSL_CTX *context = NULL;
    SSL *session = NULL;
    X509 *peer = NULL;
    char key_path[1024];
    char cert_path[1024];
    int handshake_result;
    opencloud_transport_result result = OPENCLOUD_TRANSPORT_ERROR_TLS;

    if (channel == NULL || socket_handle < 0 || socket_handle > INT_MAX ||
        identity_directory == NULL || trusted_peer_certificate == NULL ||
        (expected_peer_fingerprint != NULL && strlen(expected_peer_fingerprint) != 95U) ||
        (authenticated_fingerprint != NULL &&
         fingerprint_capacity < OPENCLOUD_IDENTITY_FINGERPRINT_MAX) ||
        !make_identity_path(key_path, sizeof(key_path), identity_directory, "node-key.pem") ||
        !make_identity_path(cert_path, sizeof(cert_path), identity_directory, "node-cert.pem")) {
        return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    }
    channel->context = NULL;
    channel->session = NULL;

#if defined(SO_NOSIGPIPE) && !defined(_WIN32)
    {
        int no_sigpipe = 1;
        if (setsockopt((int)socket_handle, SOL_SOCKET, SO_NOSIGPIPE,
                       &no_sigpipe, (socklen_t)sizeof(no_sigpipe)) != 0)
            return OPENCLOUD_TRANSPORT_ERROR_IO;
    }
#endif
    context = SSL_CTX_new(TLS_method());
    if (context == NULL ||
        SSL_CTX_set_min_proto_version(context, TLS1_3_VERSION) != 1 ||
        SSL_CTX_use_certificate_chain_file(context, cert_path) != 1 ||
        SSL_CTX_use_PrivateKey_file(context, key_path, SSL_FILETYPE_PEM) != 1 ||
        SSL_CTX_check_private_key(context) != 1 ||
        SSL_CTX_load_verify_locations(context, trusted_peer_certificate, NULL) != 1) {
        goto cleanup;
    }

    SSL_CTX_set_verify(context,
        SSL_VERIFY_PEER | (server ? SSL_VERIFY_FAIL_IF_NO_PEER_CERT : 0), NULL);
    session = SSL_new(context);
    if (session == NULL || SSL_set_fd(session, (int)socket_handle) != 1) goto cleanup;

    handshake_result = server ? SSL_accept(session) : SSL_connect(session);
    if (handshake_result != 1) goto cleanup;

    peer = SSL_get_peer_certificate(session);
    if (peer == NULL ||
        (expected_peer_fingerprint != NULL &&
         !fingerprint_matches(peer, expected_peer_fingerprint)) ||
        (authenticated_fingerprint != NULL &&
         !fingerprint_format(peer, authenticated_fingerprint, fingerprint_capacity))) {
        result = OPENCLOUD_TRANSPORT_ERROR_PEER;
        goto cleanup;
    }

    channel->context = context;
    channel->session = session;
    X509_free(peer);
    return OPENCLOUD_TRANSPORT_OK;

cleanup:
    X509_free(peer);
    SSL_free(session);
    SSL_CTX_free(context);
    return result;
}

opencloud_transport_result opencloud_tls_channel_accept(
    opencloud_tls_channel *channel, intptr_t socket_handle,
    const char *identity_directory, const char *trusted_peer_certificate,
    const char *expected_peer_fingerprint)
{
    return channel_handshake(channel, socket_handle, identity_directory,
        trusted_peer_certificate, expected_peer_fingerprint, NULL, 0U, 1);
}


opencloud_transport_result opencloud_tls_channel_accept_bundle(
    opencloud_tls_channel *channel, intptr_t socket_handle,
    const char *identity_directory, const char *trusted_peer_bundle,
    char *authenticated_fingerprint, size_t fingerprint_capacity)
{
    if (authenticated_fingerprint == NULL ||
        fingerprint_capacity < OPENCLOUD_IDENTITY_FINGERPRINT_MAX)
        return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    return channel_handshake(channel, socket_handle, identity_directory,
        trusted_peer_bundle, NULL, authenticated_fingerprint,
        fingerprint_capacity, 1);
}

opencloud_transport_result opencloud_tls_channel_connect(
    opencloud_tls_channel *channel, intptr_t socket_handle,
    const char *identity_directory, const char *trusted_peer_certificate,
    const char *expected_peer_fingerprint)
{
    return channel_handshake(channel, socket_handle, identity_directory,
        trusted_peer_certificate, expected_peer_fingerprint, NULL, 0U, 0);
}

opencloud_transport_result opencloud_tls_channel_write(
    opencloud_tls_channel *channel, const void *data, size_t length)
{
    SSL *session;
    size_t written = 0U;
    if (channel == NULL || channel->session == NULL ||
        (data == NULL && length != 0U) || length > (size_t)INT_MAX) {
        return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    }
    session = (SSL *)channel->session;
#if defined(_WIN32)
    if (SSL_write_ex(session, data, length, &written) != 1 || written != length) {
#else
    if (ssl_write_ex_without_sigpipe(session, data, length, &written) != 1 || written != length) {
#endif
        return OPENCLOUD_TRANSPORT_ERROR_IO;
    }
    return OPENCLOUD_TRANSPORT_OK;
}

opencloud_transport_result opencloud_tls_channel_read(
    opencloud_tls_channel *channel, void *buffer, size_t capacity, size_t *bytes_read)
{
    SSL *session;
    if (channel == NULL || channel->session == NULL || buffer == NULL ||
        capacity == 0U || bytes_read == NULL) return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    session = (SSL *)channel->session;
    if (SSL_read_ex(session, buffer, capacity, bytes_read) != 1) {
        *bytes_read = 0U;
        return OPENCLOUD_TRANSPORT_ERROR_IO;
    }
    return OPENCLOUD_TRANSPORT_OK;
}

void opencloud_tls_channel_close(opencloud_tls_channel *channel)
{
    if (channel == NULL) return;
    if (channel->session != NULL) {
        SSL *session = (SSL *)channel->session;
#if defined(_WIN32)
        (void)SSL_shutdown(session);
#else
        (void)ssl_shutdown_without_sigpipe(session);
#endif
        SSL_free(session);
    }
    if (channel->context != NULL) SSL_CTX_free((SSL_CTX *)channel->context);
    channel->session = NULL;
    channel->context = NULL;
}

const char *opencloud_transport_result_name(opencloud_transport_result result)
{
    switch (result) {
    case OPENCLOUD_TRANSPORT_OK: return "ok";
    case OPENCLOUD_TRANSPORT_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_TRANSPORT_ERROR_TLS: return "TLS handshake or setup failed";
    case OPENCLOUD_TRANSPORT_ERROR_PEER: return "peer certificate fingerprint mismatch";
    case OPENCLOUD_TRANSPORT_ERROR_IO: return "TLS read/write failed";
    default: return "unknown transport error";
    }
}
