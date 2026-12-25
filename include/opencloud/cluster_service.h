#ifndef OPENCLOUD_CLUSTER_SERVICE_H
#define OPENCLOUD_CLUSTER_SERVICE_H

#include "opencloud/cluster.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*opencloud_cluster_continue_fn)(void *context);

/* Coordinator service for one explicitly configured peer identity.
 * Re-run with another --peer-id/--peer-cert/--peer-fingerprint to serve
 * additional approved peers. The trust registry may contain up to 64 peers.
 */
/* Multi-peer coordinator. trusted_peer_bundle must contain the public certificates
 * for the approved peers in trust_path. Connections are dispatched concurrently. */
int opencloud_cluster_serve(
    const char *bind_host, const char *service,
    const char *identity_directory, const char *trust_path,
    const char *trusted_peer_bundle, const char *inventory_snapshot_path,
    uint64_t heartbeat_timeout_seconds,
    opencloud_cluster_continue_fn should_continue, void *context);

int opencloud_cluster_serve_peer(
    const char *bind_host, const char *service,
    const char *identity_directory, const char *trust_path,
    const char *peer_id, const char *peer_certificate,
    const char *peer_fingerprint, uint64_t heartbeat_timeout_seconds,
    opencloud_cluster_continue_fn should_continue, void *context);

/* Agent connects once, sends JOIN, periodic HEARTBEATs, then LEAVE on clean stop. */
int opencloud_cluster_agent_run(
    const char *host, const char *service,
    const char *identity_directory, const char *coordinator_certificate,
    const char *coordinator_fingerprint, const char *node_id,
    uint32_t heartbeat_interval_seconds,
    opencloud_cluster_continue_fn should_continue, void *context);

#ifdef __cplusplus
}
#endif
#endif
