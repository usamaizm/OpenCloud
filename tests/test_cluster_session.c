#include "opencloud/cluster_session.h"
#include "opencloud/cluster.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    opencloud_cluster_session coordinator;
    opencloud_cluster_session worker;
    opencloud_cluster_session next_connection;
    unsigned char envelope[128];
    unsigned char old_envelopes[4][128];
    size_t old_envelope_lengths[4] = {0U, 0U, 0U, 0U};
    unsigned char output[32];
    size_t envelope_length = 0U;
    size_t output_length = 0U;
    static const char payload[] = "heartbeat";

    assert(opencloud_cluster_session_init(&coordinator) ==
        OPENCLOUD_CLUSTER_SESSION_OK);
    assert(opencloud_cluster_session_accept_challenge(&worker,
        coordinator.challenge) == OPENCLOUD_CLUSTER_SESSION_OK);
    assert(opencloud_cluster_session_encode(&worker, payload,
        sizeof(payload), envelope, sizeof(envelope), &envelope_length) ==
        OPENCLOUD_CLUSTER_SESSION_OK);
    assert(opencloud_cluster_session_decode(&coordinator, envelope,
        envelope_length, output, sizeof(output), &output_length) ==
        OPENCLOUD_CLUSTER_SESSION_OK);
    assert(output_length == sizeof(payload));
    assert(memcmp(output, payload, sizeof(payload)) == 0);

    /*
     * All legacy cluster application message types use the same envelope.
     * Retain the final old-session frame to verify it cannot cross reconnect.
     */
    {
        static const uint16_t message_types[] = {
            OPENCLOUD_MESSAGE_CLUSTER_JOIN,
            OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT,
            OPENCLOUD_MESSAGE_CLUSTER_LEAVE,
            OPENCLOUD_MESSAGE_CLUSTER_INVENTORY
        };
        unsigned int i;
        unsigned char message_payload[2];
        for (i = 0U; i < (unsigned int)(sizeof(message_types) / sizeof(message_types[0])); ++i) {
            message_payload[0] = (unsigned char)(message_types[i] >> 8);
            message_payload[1] = (unsigned char)message_types[i];
            assert(opencloud_cluster_session_encode(&worker, message_payload,
                sizeof(message_payload), envelope, sizeof(envelope), &envelope_length) ==
                OPENCLOUD_CLUSTER_SESSION_OK);
            assert(opencloud_cluster_session_decode(&coordinator, envelope,
                envelope_length, output, sizeof(output), &output_length) ==
                OPENCLOUD_CLUSTER_SESSION_OK);
            assert(output_length == sizeof(message_payload));
            assert(memcmp(output, message_payload, sizeof(message_payload)) == 0);
            (void)memcpy(old_envelopes[i], envelope, envelope_length);
            old_envelope_lengths[i] = envelope_length;
        }
    }

    /* The reverse direction has an independent sequence counter. */
    assert(opencloud_cluster_session_encode(&coordinator, "ack", 4U,
        envelope, sizeof(envelope), &envelope_length) ==
        OPENCLOUD_CLUSTER_SESSION_OK);
    assert(opencloud_cluster_session_decode(&worker, envelope, envelope_length,
        output, sizeof(output), &output_length) == OPENCLOUD_CLUSTER_SESSION_OK);
    assert(output_length == 4U && memcmp(output, "ack", 4U) == 0);

    /* Replaying the same envelope in one session is rejected. */
    assert(opencloud_cluster_session_decode(&coordinator, envelope,
        envelope_length, output, sizeof(output), &output_length) ==
        OPENCLOUD_CLUSTER_SESSION_ERROR_SEQUENCE);

    /* A reconnect receives a new challenge; old frames cannot cross sessions. */
    assert(opencloud_cluster_session_init(&next_connection) ==
        OPENCLOUD_CLUSTER_SESSION_OK);
    assert(memcmp(coordinator.challenge, next_connection.challenge,
        OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE) != 0);
    {
        unsigned int i;
        for (i = 0U; i < 4U; ++i) {
            assert(opencloud_cluster_session_decode(&next_connection,
                old_envelopes[i], old_envelope_lengths[i], output,
                sizeof(output), &output_length) ==
                OPENCLOUD_CLUSTER_SESSION_ERROR_REPLAY);
        }
    }

    /* Sequence numbers must be exact and payloads remain hidden on failure. */
    assert(opencloud_cluster_session_accept_challenge(&worker,
        next_connection.challenge) == OPENCLOUD_CLUSTER_SESSION_OK);
    assert(opencloud_cluster_session_encode(&worker, payload,
        sizeof(payload), envelope, sizeof(envelope), &envelope_length) ==
        OPENCLOUD_CLUSTER_SESSION_OK);
    envelope[1U] = 2U;
    assert(opencloud_cluster_session_decode(&next_connection, envelope,
        envelope_length, output, sizeof(output), &output_length) ==
        OPENCLOUD_CLUSTER_SESSION_ERROR_VERSION);
    envelope[1U] = (unsigned char)OPENCLOUD_CLUSTER_SESSION_VERSION;
    envelope[OPENCLOUD_CLUSTER_SESSION_VERSION_SIZE +
        OPENCLOUD_CLUSTER_SESSION_CHALLENGE_SIZE + 7U] = 1U;
    assert(opencloud_cluster_session_decode(&next_connection, envelope,
        envelope_length, output, sizeof(output), &output_length) ==
        OPENCLOUD_CLUSTER_SESSION_ERROR_SEQUENCE);
    assert(opencloud_cluster_session_decode(&next_connection, envelope,
        OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE - 1U, output, sizeof(output),
        &output_length) == OPENCLOUD_CLUSTER_SESSION_ERROR_ARGUMENT);

    assert(opencloud_cluster_session_encode(&worker, payload,
        sizeof(payload), envelope, 1U, &envelope_length) ==
        OPENCLOUD_CLUSTER_SESSION_ERROR_CAPACITY);
    (void)puts("OpenCloud cluster session replay tests passed.");
    return 0;
}
