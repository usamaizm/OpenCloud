#ifndef OPENCLOUD_IDENTITY_H
#define OPENCLOUD_IDENTITY_H

#include <stddef.h>
#include <openssl/sha.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_IDENTITY_FINGERPRINT_MAX (SHA256_DIGEST_LENGTH * 3)

typedef enum opencloud_identity_result {
    OPENCLOUD_IDENTITY_OK = 0,
    OPENCLOUD_IDENTITY_ERROR_ARGUMENT,
    OPENCLOUD_IDENTITY_ERROR_EXISTS,
    OPENCLOUD_IDENTITY_ERROR_IO,
    OPENCLOUD_IDENTITY_ERROR_CRYPTO,
    OPENCLOUD_IDENTITY_ERROR_INVALID
} opencloud_identity_result;

opencloud_identity_result opencloud_identity_create(const char *directory, const char *node_id);
opencloud_identity_result opencloud_identity_fingerprint(const char *directory, char *output, size_t output_size);
const char *opencloud_identity_result_name(opencloud_identity_result result);

#ifdef __cplusplus
}
#endif
#endif
