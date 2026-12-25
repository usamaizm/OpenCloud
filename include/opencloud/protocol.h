#ifndef OPENCLOUD_PROTOCOL_H
#define OPENCLOUD_PROTOCOL_H

#include "opencloud/transport.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_PROTOCOL_VERSION 1U
#define OPENCLOUD_PROTOCOL_MAX_PAYLOAD (1024U * 1024U)
#define OPENCLOUD_PROTOCOL_HEADER_SIZE 12U

typedef struct opencloud_message {
    uint16_t type;
    uint32_t payload_length;
} opencloud_message;

/* Wire header: "OCLD", version:u16, type:u16, payload_length:u32 (network byte order).
 * Payload is supplied by the caller; no implicit allocation is performed.
 */
opencloud_transport_result opencloud_protocol_send(
    opencloud_tls_channel *channel, uint16_t type,
    const void *payload, uint32_t payload_length);
opencloud_transport_result opencloud_protocol_receive(
    opencloud_tls_channel *channel, opencloud_message *message,
    void *payload_buffer, size_t payload_capacity);

#ifdef __cplusplus
}
#endif
#endif
