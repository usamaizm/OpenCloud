#ifndef OPENCLOUD_CLUSTER_H
#define OPENCLOUD_CLUSTER_H

#include "opencloud/protocol.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_CLUSTER_MAX_PEERS 64U
#define OPENCLOUD_CLUSTER_NODE_ID_SIZE 64U
#define OPENCLOUD_CLUSTER_FINGERPRINT_SIZE 96U
#define OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE (OPENCLOUD_CLUSTER_NODE_ID_SIZE + OPENCLOUD_CLUSTER_FINGERPRINT_SIZE)

#define OPENCLOUD_MESSAGE_CLUSTER_JOIN 0x0101U
#define OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT 0x0102U
#define OPENCLOUD_MESSAGE_CLUSTER_LEAVE 0x0103U
#define OPENCLOUD_MESSAGE_CLUSTER_INVENTORY 0x0104U
#define OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE 300U

typedef enum opencloud_cluster_peer_state {
    OPENCLOUD_CLUSTER_PEER_UNUSED = 0,
    OPENCLOUD_CLUSTER_PEER_APPROVED,
    OPENCLOUD_CLUSTER_PEER_ONLINE,
    OPENCLOUD_CLUSTER_PEER_STALE,
    OPENCLOUD_CLUSTER_PEER_OFFLINE
} opencloud_cluster_peer_state;

typedef enum opencloud_cluster_role {
    OPENCLOUD_CLUSTER_ROLE_UNASSIGNED = 0,
    OPENCLOUD_CLUSTER_ROLE_WORKER,
    OPENCLOUD_CLUSTER_ROLE_OBSERVER,
    OPENCLOUD_CLUSTER_ROLE_OPERATOR
} opencloud_cluster_role;

typedef enum opencloud_cluster_result {
    OPENCLOUD_CLUSTER_OK = 0,
    OPENCLOUD_CLUSTER_ERROR_ARGUMENT,
    OPENCLOUD_CLUSTER_ERROR_CAPACITY,
    OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED,
    OPENCLOUD_CLUSTER_ERROR_NOT_MEMBER,
    OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH,
    OPENCLOUD_CLUSTER_ERROR_PROTOCOL,
    OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED
} opencloud_cluster_result;

typedef struct opencloud_cluster_peer {
    char node_id[OPENCLOUD_CLUSTER_NODE_ID_SIZE];
    char fingerprint[OPENCLOUD_CLUSTER_FINGERPRINT_SIZE];
    opencloud_cluster_role role;
    uint64_t last_seen_seconds;
    uint32_t logical_cpu_count;
    uint64_t memory_bytes;
    char operating_system[64];
    char architecture[64];
    opencloud_cluster_peer_state state;
} opencloud_cluster_peer;

typedef struct opencloud_cluster {
    opencloud_cluster_peer peers[OPENCLOUD_CLUSTER_MAX_PEERS];
    size_t peer_count;
} opencloud_cluster;

typedef struct opencloud_cluster_inventory {
    char node_id[OPENCLOUD_CLUSTER_NODE_ID_SIZE];
    char fingerprint[OPENCLOUD_CLUSTER_FINGERPRINT_SIZE];
    char operating_system[64];
    char architecture[64];
    uint32_t logical_cpu_count;
    uint64_t memory_bytes;
} opencloud_cluster_inventory;

typedef struct opencloud_cluster_event {
    uint16_t message_type;
    char node_id[OPENCLOUD_CLUSTER_NODE_ID_SIZE];
    char fingerprint[OPENCLOUD_CLUSTER_FINGERPRINT_SIZE];
} opencloud_cluster_event;

void opencloud_cluster_init(opencloud_cluster *cluster);
/* Reset volatile membership after coordinator restart while preserving trust and last-known inventory. */
void opencloud_cluster_recover(opencloud_cluster *cluster);
/* Trust registry is stored as strict text and protected with owner-only permissions. */
opencloud_cluster_result opencloud_cluster_trust_save(
    const char *path, const opencloud_cluster *cluster);
opencloud_cluster_result opencloud_cluster_trust_load(
    const char *path, opencloud_cluster *cluster);
/* Persist and restore inventory only for identities already in the trust registry. */
opencloud_cluster_result opencloud_cluster_snapshot_save(
    const char *path, const opencloud_cluster *cluster);
opencloud_cluster_result opencloud_cluster_snapshot_load(
    const char *path, opencloud_cluster *cluster);
/* Approval is an explicit local operator action. Re-approving the same identity is idempotent. */
opencloud_cluster_result opencloud_cluster_approve_peer(
    opencloud_cluster *cluster, const char *node_id, const char *fingerprint);
/* Role changes are local operator policy and are persisted with the trust registry. */
opencloud_cluster_result opencloud_cluster_set_peer_role(
    opencloud_cluster *cluster, const char *node_id, opencloud_cluster_role role);
opencloud_cluster_result opencloud_cluster_authorize_message(
    const opencloud_cluster *cluster, const char *node_id, const char *fingerprint,
    uint16_t message_type);
/* Applies a decoded JOIN/HEARTBEAT/LEAVE event after TLS peer pin validation. */
opencloud_cluster_result opencloud_cluster_apply(
    opencloud_cluster *cluster, const opencloud_cluster_event *event,
    const char *authenticated_peer_fingerprint, uint64_t now_seconds);
/* Marks ONLINE peers STALE when their last heartbeat exceeds the lease. */
void opencloud_cluster_expire(opencloud_cluster *cluster, uint64_t now_seconds,
                              uint64_t heartbeat_timeout_seconds);
const opencloud_cluster_peer *opencloud_cluster_find(
    const opencloud_cluster *cluster, const char *node_id);
opencloud_cluster_result opencloud_cluster_inventory_apply(
    opencloud_cluster *cluster, const opencloud_cluster_inventory *inventory,
    const char *authenticated_peer_fingerprint);
opencloud_cluster_result opencloud_cluster_inventory_encode(
    const opencloud_cluster_inventory *inventory, unsigned char *output,
    size_t output_size);
opencloud_cluster_result opencloud_cluster_inventory_decode(
    const unsigned char *payload, size_t payload_length,
    opencloud_cluster_inventory *inventory);
opencloud_cluster_result opencloud_cluster_inventory_send(
    opencloud_tls_channel *channel, const opencloud_cluster_inventory *inventory);

/* Fixed-width, NUL-padded payload helpers; no dynamic allocation. */
opencloud_cluster_result opencloud_cluster_event_encode(
    const opencloud_cluster_event *event, unsigned char *output, size_t output_size);
opencloud_cluster_result opencloud_cluster_event_decode(
    uint16_t message_type, const unsigned char *payload, size_t payload_length,
    opencloud_cluster_event *event);
opencloud_cluster_result opencloud_cluster_send(
    opencloud_tls_channel *channel, uint16_t message_type,
    const char *node_id, const char *fingerprint);
const char *opencloud_cluster_result_name(opencloud_cluster_result result);

#ifdef __cplusplus
}
#endif
#endif
