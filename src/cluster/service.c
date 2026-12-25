#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "opencloud/cluster_service.h"
#include "opencloud/identity.h"
#include "opencloud/tcp.h"
#include "opencloud/transport.h"
#include "opencloud/platform.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#endif

static uint64_t monotonic_seconds(void)
{
#if defined(_WIN32)
    return (uint64_t)(GetTickCount64() / 1000ULL);
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) return 0U;
    return (uint64_t)value.tv_sec;
#endif
}

static void sleep_one_second(void)
{
#if defined(_WIN32)
    Sleep(1000U);
#else
    const struct timespec request = {1, 0};
    (void)nanosleep(&request, NULL);
#endif
}

int opencloud_cluster_serve_peer(
    const char *bind_host, const char *service,
    const char *identity_directory, const char *trust_path,
    const char *peer_id, const char *peer_certificate,
    const char *peer_fingerprint, uint64_t heartbeat_timeout_seconds,
    opencloud_cluster_continue_fn should_continue, void *context)
{
    opencloud_cluster registry;
    const opencloud_cluster_peer *approved;
    opencloud_socket listener = OPENCLOUD_INVALID_SOCKET;
    int result = 1;
    if (identity_directory == NULL || trust_path == NULL || peer_id == NULL ||
        peer_certificate == NULL || peer_fingerprint == NULL ||
        should_continue == NULL || heartbeat_timeout_seconds == 0U)
        return 2;
    if (opencloud_cluster_trust_load(trust_path, &registry) != OPENCLOUD_CLUSTER_OK) {
        (void)fprintf(stderr, "Cannot load cluster trust registry. Approve peers first.\n");
        return 1;
    }
    approved = opencloud_cluster_find(&registry, peer_id);
    if (approved == NULL || strcmp(approved->fingerprint, peer_fingerprint) != 0) {
        (void)fprintf(stderr, "Configured peer is not approved with this fingerprint.\n");
        return 1;
    }
    if (opencloud_tcp_listen(bind_host, service, 16, &listener) != OPENCLOUD_TCP_OK) {
        (void)fprintf(stderr, "Unable to bind cluster listener.\n");
        return 1;
    }
    (void)printf("Cluster coordinator listening for approved peer '%s' on %s.\n",
                 peer_id, service);
    while (should_continue(context) != 0) {
        opencloud_socket accepted = OPENCLOUD_INVALID_SOCKET;
        opencloud_tls_channel channel = {0};
        if (opencloud_tcp_accept(listener, &accepted) != OPENCLOUD_TCP_OK) continue;
        if (opencloud_tls_channel_accept(&channel, (intptr_t)accepted,
                identity_directory, peer_certificate, peer_fingerprint) ==
                OPENCLOUD_TRANSPORT_OK) {
            while (should_continue(context) != 0) {
                unsigned char payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE];
                opencloud_message message;
                if (opencloud_protocol_receive(&channel, &message, payload,
                        sizeof(payload)) != OPENCLOUD_TRANSPORT_OK)
                    break;
                opencloud_cluster_expire(&registry, monotonic_seconds(),
                                         heartbeat_timeout_seconds);
                if (message.type == OPENCLOUD_MESSAGE_CLUSTER_INVENTORY) {
                    opencloud_cluster_inventory inventory;
                    if (opencloud_cluster_inventory_decode(payload,
                            message.payload_length, &inventory) != OPENCLOUD_CLUSTER_OK ||
                        opencloud_cluster_inventory_apply(&registry, &inventory,
                            peer_fingerprint) != OPENCLOUD_CLUSTER_OK)
                        break;
                    (void)printf("inventory node=%s os=%s arch=%s cpus=%u memory_bytes=%llu\n",
                        inventory.node_id, inventory.operating_system,
                        inventory.architecture, (unsigned int)inventory.logical_cpu_count,
                        (unsigned long long)inventory.memory_bytes);
                } else {
                    opencloud_cluster_event event;
                    if (opencloud_cluster_event_decode(message.type, payload,
                            message.payload_length, &event) != OPENCLOUD_CLUSTER_OK ||
                        opencloud_cluster_apply(&registry, &event, peer_fingerprint,
                            monotonic_seconds()) != OPENCLOUD_CLUSTER_OK)
                        break;
                    (void)printf("cluster peer=%s event=%u state=%d\n",
                        event.node_id, (unsigned int)event.message_type,
                        (int)opencloud_cluster_find(&registry, peer_id)->state);
                }
                (void)fflush(stdout);
            }
            opencloud_tls_channel_close(&channel);
        }
        opencloud_tcp_close(accepted);
    }
    result = 0;
    opencloud_tcp_close(listener);
    return result;
}

int opencloud_cluster_agent_run(
    const char *host, const char *service,
    const char *identity_directory, const char *coordinator_certificate,
    const char *coordinator_fingerprint, const char *node_id,
    uint32_t heartbeat_interval_seconds,
    opencloud_cluster_continue_fn should_continue, void *context)
{
    opencloud_socket socket_handle = OPENCLOUD_INVALID_SOCKET;
    opencloud_tls_channel channel = {0};
    char own_fingerprint[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    int result = 1;
    if (host == NULL || service == NULL || identity_directory == NULL ||
        coordinator_certificate == NULL || coordinator_fingerprint == NULL ||
        node_id == NULL || heartbeat_interval_seconds == 0U ||
        heartbeat_interval_seconds > 3600U || should_continue == NULL)
        return 2;
    if (opencloud_identity_fingerprint(identity_directory, own_fingerprint,
            sizeof(own_fingerprint)) != OPENCLOUD_IDENTITY_OK) {
        (void)fprintf(stderr, "Unable to load local node identity.\n");
        return 1;
    }
    if (opencloud_tcp_connect(host, service, &socket_handle) != OPENCLOUD_TCP_OK) {
        (void)fprintf(stderr, "Unable to connect to cluster coordinator.\n");
        return 1;
    }
    if (opencloud_tls_channel_connect(&channel, (intptr_t)socket_handle,
            identity_directory, coordinator_certificate, coordinator_fingerprint) !=
            OPENCLOUD_TRANSPORT_OK) {
        (void)fprintf(stderr, "Coordinator TLS authentication failed.\n");
        goto cleanup;
    }
    if (opencloud_cluster_send(&channel, OPENCLOUD_MESSAGE_CLUSTER_JOIN,
            node_id, own_fingerprint) != OPENCLOUD_CLUSTER_OK)
        goto cleanup;
    {
        const opencloud_platform_info platform = opencloud_get_platform_info();
        opencloud_cluster_inventory inventory;
        (void)memset(&inventory, 0, sizeof(inventory));
        (void)snprintf(inventory.node_id, sizeof(inventory.node_id), "%s", node_id);
        (void)snprintf(inventory.fingerprint, sizeof(inventory.fingerprint), "%s", own_fingerprint);
        (void)snprintf(inventory.operating_system, sizeof(inventory.operating_system), "%s",
            platform.operating_system != NULL ? platform.operating_system : "unknown");
        (void)snprintf(inventory.architecture, sizeof(inventory.architecture), "%s",
            platform.architecture != NULL ? platform.architecture : "unknown");
        inventory.logical_cpu_count = platform.logical_cpu_count;
        inventory.memory_bytes = platform.physical_memory_bytes;
        if (opencloud_cluster_inventory_send(&channel, &inventory) != OPENCLOUD_CLUSTER_OK)
            goto cleanup;
    }
    (void)printf("Joined cluster as '%s'.\n", node_id);
    {
        uint32_t elapsed = 0U;
        while (should_continue(context) != 0) {
            sleep_one_second();
            if (should_continue(context) == 0) break;
            ++elapsed;
            if (elapsed >= heartbeat_interval_seconds) {
                elapsed = 0U;
                if (opencloud_cluster_send(&channel, OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT,
                        node_id, own_fingerprint) != OPENCLOUD_CLUSTER_OK)
                    goto cleanup;
            }
        }
    }
    (void)opencloud_cluster_send(&channel, OPENCLOUD_MESSAGE_CLUSTER_LEAVE,
        node_id, own_fingerprint);
    result = 0;
cleanup:
    opencloud_tls_channel_close(&channel);
    opencloud_tcp_close(socket_handle);
    return result;
}
