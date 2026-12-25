#ifndef OPENCLOUD_TRANSPORT_H
#define OPENCLOUD_TRANSPORT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct opencloud_tls_channel {
    void *context;
    void *session;
} opencloud_tls_channel;

typedef enum opencloud_transport_result {
    OPENCLOUD_TRANSPORT_OK = 0,
    OPENCLOUD_TRANSPORT_ERROR_ARGUMENT,
    OPENCLOUD_TRANSPORT_ERROR_TLS,
    OPENCLOUD_TRANSPORT_ERROR_PEER,
    OPENCLOUD_TRANSPORT_ERROR_IO
} opencloud_transport_result;

/* socket_handle must refer to an already-connected TCP socket.
 * Both sides require their own identity directory, the other side's trusted
 * certificate, and its independently verified SHA-256 certificate fingerprint.
 * The socket remains owned by the caller and is not closed by channel_close.
 */
opencloud_transport_result opencloud_tls_channel_accept(
    opencloud_tls_channel *channel,
    intptr_t socket_handle,
    const char *identity_directory,
    const char *trusted_peer_certificate,
    const char *expected_peer_fingerprint
);
/* Accepts any certificate in a PEM trust bundle and returns the authenticated
 * peer's SHA-256 fingerprint for lookup in the operator-approved registry. */
opencloud_transport_result opencloud_tls_channel_accept_bundle(
    opencloud_tls_channel *channel, intptr_t socket_handle,
    const char *identity_directory, const char *trusted_peer_bundle,
    char *authenticated_fingerprint, size_t fingerprint_capacity
);
opencloud_transport_result opencloud_tls_channel_connect(
    opencloud_tls_channel *channel,
    intptr_t socket_handle,
    const char *identity_directory,
    const char *trusted_peer_certificate,
    const char *expected_peer_fingerprint
);
opencloud_transport_result opencloud_tls_channel_write(
    opencloud_tls_channel *channel,
    const void *data,
    size_t length
);
opencloud_transport_result opencloud_tls_channel_read(
    opencloud_tls_channel *channel,
    void *buffer,
    size_t capacity,
    size_t *bytes_read
);
void opencloud_tls_channel_close(opencloud_tls_channel *channel);
const char *opencloud_transport_result_name(opencloud_transport_result result);

#ifdef __cplusplus
}
#endif
#endif
