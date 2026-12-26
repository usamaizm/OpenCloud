#ifndef OPENCLOUD_CLUSTER_SESSION_H
#define OPENCLOUD_CLUSTER_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include "opencloud/protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_CLUSTER_SESSION_VERSION 1U
#define OPENCLOUD_CLUSTER_SESSION_VERSION_SIZE 2U
#define OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE 32U
#define OPENCLOUD_CLUSTER_SESSION_SEQUENCE_SIZE 8U
#define OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE 42U
#define OPENCLOUD_MESSAGE_CLUSTER_SESSION_CHALLENGE 0x01F0U

typedef enum opencloud_cluster_session_result {
    OPENCLOUD_CLUSTER_SESSION_OK = 0,
    OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT,
    OPENCLOUD_CLUSTER_SESSION_ERROR_CRYPTO,
    OPENCLOUD_CLUSTER_SESSION_ERROR_CAPACITY,
    OPENCLOUD_CLUSTER_SESSION_ERROR_REPLAY,
    OPENCLOUD_CLUSTER_SESSION_ERROR_SEQUENCE,
    OPENCLOUD_CLUSTER_SESSION_ERROR_VERSION
} opencloud_cluster_session_result;

/* Per-TLS-connection state. Initialize only after TLS peer authentication.
 * Each direction has an independent sequence counter, initially zero.
 */
typedef struct opencloud_cluster_session {
    unsigned char challenge[OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE];
    uint64_t send_sequence;
    uint64_t receive_sequence;
    int initialized;
} opencloud_cluster_session;

/* Creates a fresh unpredictable challenge using OpenSSL RAND_bytes(). */
opencloud_cluster_session_result opencloud_cluster_session_init(
    opencloud_cluster_session *session);
/* Initializes the remote side from the challenge received over authenticated TLS. */
opencloud_cluster_session_result opencloud_cluster_session_accept_challenge(
    opencloud_cluster_session *session,
    const unsigned char challenge[OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE]);
/* Server sends a fresh challenge; client adopts it over authenticated TLS. */
opencloud_cluster_session_result opencloud_cluster_session_server_handshake(
    opencloud_tls_channel *channel, opencloud_cluster_session *session);
opencloud_cluster_session_result opencloud_cluster_session_client_handshake(
    opencloud_tls_channel *channel, opencloud_cluster_session *session);
/* Encodes challenge || sequence(big-endian) || payload into caller storage. */
opencloud_cluster_session_result opencloud_cluster_session_encode(
    opencloud_cluster_session *session, const void *payload, size_t payload_length,
    unsigned char *output, size_t output_capacity, size_t *output_length);
/* Verifies challenge and exact next sequence before exposing the payload. */
opencloud_cluster_session_result opencloud_cluster_session_decode(
    opencloud_cluster_session *session, const unsigned char *envelope,
    size_t envelope_length, void *payload, size_t payload_capacity,
    size_t *payload_length);

#ifdef __cplusplus
}
#endif
#endif
