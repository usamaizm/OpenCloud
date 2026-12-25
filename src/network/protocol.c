#include "opencloud/protocol.h"

#include <string.h>

static void put_u16(unsigned char *out, uint16_t value)
{
    out[0] = (unsigned char)(value >> 8);
    out[1] = (unsigned char)(value & 0xffU);
}

static void put_u32(unsigned char *out, uint32_t value)
{
    out[0] = (unsigned char)(value >> 24);
    out[1] = (unsigned char)((value >> 16) & 0xffU);
    out[2] = (unsigned char)((value >> 8) & 0xffU);
    out[3] = (unsigned char)(value & 0xffU);
}

static uint16_t get_u16(const unsigned char *in)
{
    return (uint16_t)(((uint16_t)in[0] << 8) | (uint16_t)in[1]);
}

static uint32_t get_u32(const unsigned char *in)
{
    return ((uint32_t)in[0] << 24) | ((uint32_t)in[1] << 16) |
           ((uint32_t)in[2] << 8) | (uint32_t)in[3];
}

static opencloud_transport_result read_exact(opencloud_tls_channel *channel,
                                               unsigned char *buffer, size_t length)
{
    size_t offset = 0U;
    while (offset < length) {
        size_t received = 0U;
        opencloud_transport_result result = opencloud_tls_channel_read(
            channel, buffer + offset, length - offset, &received);
        if (result != OPENCLOUD_TRANSPORT_OK || received == 0U)
            return OPENCLOUD_TRANSPORT_ERROR_IO;
        offset += received;
    }
    return OPENCLOUD_TRANSPORT_OK;
}

opencloud_transport_result opencloud_protocol_send(
    opencloud_tls_channel *channel, uint16_t type,
    const void *payload, uint32_t payload_length)
{
    unsigned char header[OPENCLOUD_PROTOCOL_HEADER_SIZE];
    if (channel == NULL || type == 0U ||
        (payload == NULL && payload_length != 0U) ||
        payload_length > OPENCLOUD_PROTOCOL_MAX_PAYLOAD)
        return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    (void)memcpy(header, "OCLD", 4U);
    put_u16(header + 4U, (uint16_t)OPENCLOUD_PROTOCOL_VERSION);
    put_u16(header + 6U, type);
    put_u32(header + 8U, payload_length);
    if (opencloud_tls_channel_write(channel, header, sizeof(header)) != OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_TRANSPORT_ERROR_IO;
    if (payload_length != 0U &&
        opencloud_tls_channel_write(channel, payload, (size_t)payload_length) != OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_TRANSPORT_ERROR_IO;
    return OPENCLOUD_TRANSPORT_OK;
}

opencloud_transport_result opencloud_protocol_receive(
    opencloud_tls_channel *channel, opencloud_message *message,
    void *payload_buffer, size_t payload_capacity)
{
    unsigned char header[OPENCLOUD_PROTOCOL_HEADER_SIZE];
    uint32_t payload_length;
    if (channel == NULL || message == NULL)
        return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    if (read_exact(channel, header, sizeof(header)) != OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_TRANSPORT_ERROR_IO;
    if (memcmp(header, "OCLD", 4U) != 0 ||
        get_u16(header + 4U) != (uint16_t)OPENCLOUD_PROTOCOL_VERSION)
        return OPENCLOUD_TRANSPORT_ERROR_PEER;
    payload_length = get_u32(header + 8U);
    if (get_u16(header + 6U) == 0U || payload_length > OPENCLOUD_PROTOCOL_MAX_PAYLOAD ||
        (size_t)payload_length > payload_capacity ||
        (payload_length != 0U && payload_buffer == NULL))
        return OPENCLOUD_TRANSPORT_ERROR_ARGUMENT;
    if (payload_length != 0U &&
        read_exact(channel, (unsigned char *)payload_buffer, (size_t)payload_length) !=
            OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_TRANSPORT_ERROR_IO;
    message->type = get_u16(header + 6U);
    message->payload_length = payload_length;
    return OPENCLOUD_TRANSPORT_OK;
}
