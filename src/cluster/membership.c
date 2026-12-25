#include "opencloud/cluster.h"

#include <string.h>

static int copy_identity_field(char *destination, size_t capacity, const char *source)
{
    size_t length;
    if (source == NULL) return 0;
    length = strlen(source);
    if (length == 0U || length >= capacity) return 0;
    (void)memset(destination, 0, capacity);
    (void)memcpy(destination, source, length);
    return 1;
}

static int valid_message_type(uint16_t type)
{
    return type == OPENCLOUD_MESSAGE_CLUSTER_JOIN ||
           type == OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT ||
           type == OPENCLOUD_MESSAGE_CLUSTER_LEAVE;
}

void opencloud_cluster_init(opencloud_cluster *cluster)
{
    if (cluster != NULL) (void)memset(cluster, 0, sizeof(*cluster));
}

const opencloud_cluster_peer *opencloud_cluster_find(
    const opencloud_cluster *cluster, const char *node_id)
{
    size_t i;
    if (cluster == NULL || node_id == NULL) return NULL;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, node_id) == 0)
            return &cluster->peers[i];
    }
    return NULL;
}

opencloud_cluster_result opencloud_cluster_approve_peer(
    opencloud_cluster *cluster, const char *node_id, const char *fingerprint)
{
    size_t i;
    opencloud_cluster_peer *peer = NULL;
    if (cluster == NULL || node_id == NULL || fingerprint == NULL ||
        strlen(node_id) == 0U || strlen(node_id) >= OPENCLOUD_CLUSTER_NODE_ID_SIZE ||
        strlen(fingerprint) == 0U || strlen(fingerprint) >= OPENCLOUD_CLUSTER_FINGERPRINT_SIZE)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, node_id) == 0) {
            peer = &cluster->peers[i];
            break;
        }
    }
    if (peer != NULL) {
        if (strcmp(peer->fingerprint, fingerprint) != 0)
            return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
        return OPENCLOUD_CLUSTER_OK;
    }
    if (cluster->peer_count >= OPENCLOUD_CLUSTER_MAX_PEERS)
        return OPENCLOUD_CLUSTER_ERROR_CAPACITY;
    peer = &cluster->peers[cluster->peer_count++];
    (void)memset(peer, 0, sizeof(*peer));
    if (!copy_identity_field(peer->node_id, sizeof(peer->node_id), node_id) ||
        !copy_identity_field(peer->fingerprint, sizeof(peer->fingerprint), fingerprint)) {
        (void)memset(peer, 0, sizeof(*peer));
        --cluster->peer_count;
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    }
    peer->state = OPENCLOUD_CLUSTER_PEER_APPROVED;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_apply(
    opencloud_cluster *cluster, const opencloud_cluster_event *event,
    const char *authenticated_peer_fingerprint, uint64_t now_seconds)
{
    size_t i;
    opencloud_cluster_peer *peer = NULL;
    if (cluster == NULL || event == NULL || authenticated_peer_fingerprint == NULL ||
        memchr(authenticated_peer_fingerprint, '\0', OPENCLOUD_CLUSTER_FINGERPRINT_SIZE) == NULL ||
        !valid_message_type(event->message_type) ||
        memchr(event->node_id, '\0', sizeof(event->node_id)) == NULL ||
        memchr(event->fingerprint, '\0', sizeof(event->fingerprint)) == NULL ||
        event->node_id[0] == '\0' || event->fingerprint[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, event->node_id) == 0) {
            peer = &cluster->peers[i];
            break;
        }
    }
    if (peer == NULL) return OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED;
    if (strcmp(peer->fingerprint, event->fingerprint) != 0 ||
        strcmp(event->fingerprint, authenticated_peer_fingerprint) != 0)
        return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
    if (event->message_type == OPENCLOUD_MESSAGE_CLUSTER_JOIN) {
        peer->state = OPENCLOUD_CLUSTER_PEER_ONLINE;
        peer->last_seen_seconds = now_seconds;
        return OPENCLOUD_CLUSTER_OK;
    }
    if (peer->state != OPENCLOUD_CLUSTER_PEER_ONLINE &&
        peer->state != OPENCLOUD_CLUSTER_PEER_STALE)
        return OPENCLOUD_CLUSTER_ERROR_NOT_MEMBER;
    if (event->message_type == OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT) {
        peer->state = OPENCLOUD_CLUSTER_PEER_ONLINE;
        peer->last_seen_seconds = now_seconds;
    } else {
        peer->state = OPENCLOUD_CLUSTER_PEER_OFFLINE;
        peer->last_seen_seconds = now_seconds;
    }
    return OPENCLOUD_CLUSTER_OK;
}

void opencloud_cluster_expire(opencloud_cluster *cluster, uint64_t now_seconds,
                              uint64_t heartbeat_timeout_seconds)
{
    size_t i;
    if (cluster == NULL || heartbeat_timeout_seconds == 0U) return;
    for (i = 0U; i < cluster->peer_count; ++i) {
        opencloud_cluster_peer *peer = &cluster->peers[i];
        if (peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE &&
            now_seconds >= peer->last_seen_seconds &&
            now_seconds - peer->last_seen_seconds > heartbeat_timeout_seconds)
            peer->state = OPENCLOUD_CLUSTER_PEER_STALE;
    }
}

opencloud_cluster_result opencloud_cluster_event_encode(
    const opencloud_cluster_event *event, unsigned char *output, size_t output_size)
{
    if (event == NULL || output == NULL || output_size < OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE ||
        !valid_message_type(event->message_type) || event->node_id[0] == '\0' ||
        event->fingerprint[0] == '\0' ||
        memchr(event->node_id, '\0', sizeof(event->node_id)) == NULL ||
        memchr(event->fingerprint, '\0', sizeof(event->fingerprint)) == NULL)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    (void)memset(output, 0, OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE);
    (void)memcpy(output, event->node_id, strlen(event->node_id));
    (void)memcpy(output + OPENCLOUD_CLUSTER_NODE_ID_SIZE,
                 event->fingerprint, strlen(event->fingerprint));
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_event_decode(
    uint16_t message_type, const unsigned char *payload, size_t payload_length,
    opencloud_cluster_event *event)
{
    if (!valid_message_type(message_type) || payload == NULL || event == NULL ||
        payload_length != OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    if (memchr(payload, '\0', OPENCLOUD_CLUSTER_NODE_ID_SIZE) == NULL ||
        memchr(payload + OPENCLOUD_CLUSTER_NODE_ID_SIZE, '\0',
               OPENCLOUD_CLUSTER_FINGERPRINT_SIZE) == NULL)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    (void)memset(event, 0, sizeof(*event));
    event->message_type = message_type;
    (void)memcpy(event->node_id, payload, OPENCLOUD_CLUSTER_NODE_ID_SIZE);
    (void)memcpy(event->fingerprint, payload + OPENCLOUD_CLUSTER_NODE_ID_SIZE,
                 OPENCLOUD_CLUSTER_FINGERPRINT_SIZE);
    if (event->node_id[0] == '\0' || event->fingerprint[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_send(
    opencloud_tls_channel *channel, uint16_t message_type,
    const char *node_id, const char *fingerprint)
{
    opencloud_cluster_event event;
    unsigned char payload[OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE];
    if (channel == NULL || node_id == NULL || fingerprint == NULL ||
        !valid_message_type(message_type))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    (void)memset(&event, 0, sizeof(event));
    event.message_type = message_type;
    if (!copy_identity_field(event.node_id, sizeof(event.node_id), node_id) ||
        !copy_identity_field(event.fingerprint, sizeof(event.fingerprint), fingerprint))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    if (opencloud_cluster_event_encode(&event, payload, sizeof(payload)) != OPENCLOUD_CLUSTER_OK)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    if (opencloud_protocol_send(channel, message_type, payload, (uint32_t)sizeof(payload)) !=
        OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}

const char *opencloud_cluster_result_name(opencloud_cluster_result result)
{
    switch (result) {
    case OPENCLOUD_CLUSTER_OK: return "ok";
    case OPENCLOUD_CLUSTER_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_CLUSTER_ERROR_CAPACITY: return "peer capacity reached";
    case OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED: return "peer is not approved";
    case OPENCLOUD_CLUSTER_ERROR_NOT_MEMBER: return "peer has not joined";
    case OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH: return "peer identity mismatch";
    case OPENCLOUD_CLUSTER_ERROR_PROTOCOL: return "invalid cluster protocol message";
    default: return "unknown cluster error";
    }
}
