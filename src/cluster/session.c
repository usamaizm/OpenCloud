#include "opencloud/cluster_session.h"
#include "opencloud/protocol.h"

#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <string.h>

static void put_u16(unsigned char *out, uint16_t value)
{
    out[0] = (unsigned char)(value >> 8);
    out[1] = (unsigned char)(value & 0xffU);
}

static uint16_t get_u16(const unsigned char *in)
{
    return (uint16_t)(((uint16_t)in[0] << 8) | (uint16_t)in[1]);
}

static void put_u64(unsigned char *out, uint64_t value)
{
    size_t i;
    for (i = 0U; i < 8U; ++i)
        out[i] = (unsigned char)(value >> ((7U - i) * 8U));
}

static uint64_t get_u64(const unsigned char *in)
{
    uint64_t value = 0U;
    size_t i;
    for (i = 0U; i < 8U; ++i)
        value = (value << 8) | (uint64_t)in[i];
    return value;
}

opencloud_cluster_session_result opencloud_cluster_session_init(
    opencloud_cluster_session *session)
{
    if (session == NULL) return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    (void)memset(session, 0, sizeof(*session));
    if (RAND_bytes(session->challenge,
            (int)sizeof(session->challenge)) != 1) {
        OPENSSL_cleanse(session, sizeof(*session));
        return OPENCLOUD_CLUSTER_SESSION_ERROR_CRYPTO;
    }
    session->initialized = 1;
    return OPENCLOUD_CLUSTER_SESSION_OK;
}

opencloud_cluster_session_result opencloud_cluster_session_server_handshake(
    opencloud_tls_channel *channel, opencloud_cluster_session *session)
{
    if (channel == NULL || session == NULL)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    if (opencloud_cluster_session_init(session) != OPENCLOUD_CLUSTER_SESSION_OK)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_CRYPTO;
    if (opencloud_protocol_send(channel, OPENCLOUD_MESSAGE_CLUSTER_SESSION_CHALLENGE,
            session->challenge, OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE) !=
            OPENCLOUD_TRANSPORT_OK) {
        OPENSSL_cleanse(session, sizeof(*session));
        return OPENCLOUD_CLUSTER_SESSION_ERROR_CRYPTO;
    }
    return OPENCLOUD_CLUSTER_SESSION_OK;
}

opencloud_cluster_session_result opencloud_cluster_session_client_handshake(
    opencloud_tls_channel *channel, opencloud_cluster_session *session)
{
    unsigned char challenge[OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE];
    opencloud_message message;
    if (channel == NULL || session == NULL)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    if (opencloud_protocol_receive(channel, &message, challenge, sizeof(challenge)) !=
            OPENCLOUD_TRANSPORT_OK ||
        message.type != OPENCLOUD_MESSAGE_CLUSTER_SESSION_CHALLENGE ||
        message.payload_length != OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_CRYPTO;
    return opencloud_cluster_session_accept_challenge(session, challenge);
}

opencloud_cluster_session_result opencloud_cluster_session_accept_challenge(
    opencloud_cluster_session *session,
    const unsigned char challenge[OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE])
{
    if (session == NULL || challenge == NULL)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    (void)memset(session, 0, sizeof(*session));
    (void)memcpy(session->challenge, challenge, sizeof(session->challenge));
    session->initialized = 1;
    return OPENCLOUD_CLUSTER_SESSION_OK;
}

opencloud_cluster_session_result opencloud_cluster_session_encode(
    opencloud_cluster_session *session, const void *payload, size_t payload_length,
    unsigned char *output, size_t output_capacity, size_t *output_length)
{
    if (session == NULL || session->initialized == 0 || output == NULL ||
        output_length == NULL || (payload == NULL && payload_length != 0U))
        return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    if (payload_length > SIZE_MAX - OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE ||
        output_capacity < OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE + payload_length)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_CAPACITY;
    if (session->send_sequence == UINT64_MAX)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_SEQUENCE;
    put_u16(output, (uint16_t)OPENCLOUD_CLUSTER_SESSION_VERSION);
    (void)memcpy(output + OPENCLOUD_CLUSTER_SESSION_VERSION_SIZE,
        session->challenge, sizeof(session->challenge));
    put_u64(output + OPENCLOUD_CLUSTER_SESSION_VERSION_SIZE +
        OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE, session->send_sequence);
    if (payload_length != 0U)
        (void)memcpy(output + OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE,
            payload, payload_length);
    *output_length = OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE + payload_length;
    ++session->send_sequence;
    return OPENCLOUD_CLUSTER_SESSION_OK;
}

opencloud_cluster_session_result opencloud_cluster_session_decode(
    opencloud_cluster_session *session, const unsigned char *envelope,
    size_t envelope_length, void *payload, size_t payload_capacity,
    size_t *payload_length)
{
    uint64_t sequence;
    size_t body_length;
    if (session == NULL || session->initialized == 0 || envelope == NULL ||
        payload_length == NULL)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    if (envelope_length < OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT;
    if (get_u16(envelope) != (uint16_t)OPENCLOUD_CLUSTER_SESSION_VERSION)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_VERSION;
    if (CRYPTO_memcmp(envelope + OPENCLOUD_CLUSTER_SESSION_VERSION_SIZE,
            session->challenge, OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE) != 0)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_REPLAY;
    sequence = get_u64(envelope + OPENCLOUD_CLUSTER_SESSION_VERSION_SIZE +
        OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE);
    if (sequence != session->receive_sequence)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_SEQUENCE;
    body_length = envelope_length - OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE;
    if (body_length > payload_capacity || (body_length != 0U && payload == NULL))
        return OPENCLOUD_CLUSTER_SESSION_ERROR_CAPACITY;
    if (session->receive_sequence == UINT64_MAX)
        return OPENCLOUD_CLUSTER_SESSION_ERROR_SEQUENCE;
    if (body_length != 0U)
        (void)memcpy(payload, envelope + OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE,
            body_length);
    *payload_length = body_length;
    ++session->receive_sequence;
    return OPENCLOUD_CLUSTER_SESSION_OK;
}
