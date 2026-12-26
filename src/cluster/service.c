#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "opencloud/cluster_service.h"
#include "opencloud/cluster_session.h"
#include "opencloud/identity.h"
#include "opencloud/tcp.h"
#include "opencloud/transport.h"
#include "opencloud/platform.h"

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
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

static void sleep_milliseconds(uint32_t milliseconds)
{
#if defined(_WIN32)
    Sleep((DWORD)milliseconds);
#else
    struct timespec request;
    request.tv_sec = (time_t)(milliseconds / 1000U);
    request.tv_nsec = (long)(milliseconds % 1000U) * 1000000L;
    (void)nanosleep(&request, NULL);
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


#if defined(_WIN32)
typedef CRITICAL_SECTION oc_cluster_mutex;
typedef HANDLE oc_cluster_thread;
static void oc_mutex_init(oc_cluster_mutex *m) { InitializeCriticalSection(m); }
static void oc_mutex_lock(oc_cluster_mutex *m) { EnterCriticalSection(m); }
static void oc_mutex_unlock(oc_cluster_mutex *m) { LeaveCriticalSection(m); }
static void oc_mutex_destroy(oc_cluster_mutex *m) { DeleteCriticalSection(m); }
static void oc_thread_join(oc_cluster_thread t) { (void)WaitForSingleObject(t, INFINITE); CloseHandle(t); }
#else
#include <pthread.h>
typedef pthread_mutex_t oc_cluster_mutex;
typedef pthread_t oc_cluster_thread;
static void oc_mutex_init(oc_cluster_mutex *m) { (void)pthread_mutex_init(m, NULL); }
static void oc_mutex_lock(oc_cluster_mutex *m) { (void)pthread_mutex_lock(m); }
static void oc_mutex_unlock(oc_cluster_mutex *m) { (void)pthread_mutex_unlock(m); }
static void oc_mutex_destroy(oc_cluster_mutex *m) { (void)pthread_mutex_destroy(m); }
static void oc_thread_join(oc_cluster_thread t) { (void)pthread_join(t, NULL); }
#endif

typedef struct oc_cluster_server oc_cluster_server;
typedef struct oc_cluster_peer_task {
    oc_cluster_server *server;
    opencloud_socket socket_handle;
    opencloud_tls_channel channel;
    opencloud_cluster_session session;
    char fingerprint[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    size_t peer_index;
    int active;
    int started;
    oc_cluster_thread thread;
} oc_cluster_peer_task;

struct oc_cluster_server {
    opencloud_cluster registry;
    oc_cluster_mutex mutex;
    oc_cluster_peer_task tasks[OPENCLOUD_CLUSTER_MAX_PEERS];
    int occupied[OPENCLOUD_CLUSTER_MAX_PEERS];
    uint64_t heartbeat_timeout_seconds;
    const char *snapshot_path;
    opencloud_cluster_continue_fn should_continue;
    void *callback_context;
};

static void oc_cluster_task_finish(oc_cluster_peer_task *task)
{
    oc_cluster_server *server = task->server;
    opencloud_tls_channel_close(&task->channel);
    opencloud_tcp_close(task->socket_handle);
    oc_mutex_lock(&server->mutex);
    server->occupied[task->peer_index] = 0;
    task->active = 0;
    oc_mutex_unlock(&server->mutex);
}

#if defined(_WIN32)
static DWORD WINAPI oc_cluster_peer_main(LPVOID argument)
#else
static void *oc_cluster_peer_main(void *argument)
#endif
{
    oc_cluster_peer_task *task = (oc_cluster_peer_task *)argument;
    oc_cluster_server *server = task->server;
    while (server->should_continue(server->callback_context) != 0) {
        unsigned char wire_payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE + OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE];
        unsigned char payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE];
        size_t payload_length = 0U;
        opencloud_message message;
        if (opencloud_protocol_receive(&task->channel, &message, wire_payload,
                sizeof(wire_payload)) != OPENCLOUD_TRANSPORT_OK ||
            opencloud_cluster_session_decode(&task->session, wire_payload,
                message.payload_length, payload, sizeof(payload),
                &payload_length) != OPENCLOUD_CLUSTER_SESSION_OK)
            break;
        message.payload_length = (uint32_t)payload_length;
        oc_mutex_lock(&server->mutex);
        opencloud_cluster_expire(&server->registry, monotonic_seconds(),
                                 server->heartbeat_timeout_seconds);
        if (message.type == OPENCLOUD_MESSAGE_CLUSTER_INVENTORY) {
            opencloud_cluster_inventory inventory;
            if (opencloud_cluster_inventory_decode(payload, message.payload_length,
                    &inventory) != OPENCLOUD_CLUSTER_OK ||
                opencloud_cluster_inventory_apply(&server->registry, &inventory,
                    task->fingerprint) != OPENCLOUD_CLUSTER_OK) {
                oc_mutex_unlock(&server->mutex);
                break;
            }
            if (opencloud_cluster_snapshot_save(server->snapshot_path,
                    &server->registry) != OPENCLOUD_CLUSTER_OK) {
                (void)fprintf(stderr, "Unable to persist inventory snapshot.\n");
                oc_mutex_unlock(&server->mutex);
                break;
            }
            (void)printf("inventory node=%s os=%s arch=%s cpus=%u memory_bytes=%llu\n",
                inventory.node_id, inventory.operating_system, inventory.architecture,
                (unsigned int)inventory.logical_cpu_count,
                (unsigned long long)inventory.memory_bytes);
        } else {
            opencloud_cluster_event event;
            if (opencloud_cluster_event_decode(message.type, payload,
                    message.payload_length, &event) != OPENCLOUD_CLUSTER_OK ||
                opencloud_cluster_apply(&server->registry, &event, task->fingerprint,
                    monotonic_seconds()) != OPENCLOUD_CLUSTER_OK) {
                oc_mutex_unlock(&server->mutex);
                break;
            }
            {
                const opencloud_cluster_peer *peer =
                    opencloud_cluster_find(&server->registry, event.node_id);
                (void)printf("cluster peer=%s event=%u state=%d\n",
                    event.node_id, (unsigned int)event.message_type,
                    peer != NULL ? (int)peer->state : -1);
            }
        }
        (void)fflush(stdout);
        oc_mutex_unlock(&server->mutex);
    }
    oc_cluster_task_finish(task);
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

static int oc_cluster_start_task(oc_cluster_server *server, opencloud_socket socket_handle,
    opencloud_tls_channel *channel, const char *fingerprint, size_t peer_index,
    const opencloud_cluster_session *session)
{
    size_t i;
    oc_cluster_peer_task *task = NULL;
    oc_mutex_lock(&server->mutex);
    if (server->occupied[peer_index] != 0) {
        for (i = 0U; i < OPENCLOUD_CLUSTER_MAX_PEERS; ++i) {
            if (server->tasks[i].active != 0 &&
                server->tasks[i].peer_index == peer_index) {
                opencloud_tcp_interrupt(server->tasks[i].socket_handle);
                break;
            }
        }
        oc_mutex_unlock(&server->mutex);
        for (i = 0U; i < 20U; ++i) {
            sleep_milliseconds(100U);
            oc_mutex_lock(&server->mutex);
            if (server->occupied[peer_index] == 0) {
                oc_mutex_unlock(&server->mutex);
                return oc_cluster_start_task(server, socket_handle, channel,
                    fingerprint, peer_index, session);
            }
            oc_mutex_unlock(&server->mutex);
        }
        return 0;
    }
    for (i = 0U; i < OPENCLOUD_CLUSTER_MAX_PEERS; ++i) {
        if (server->tasks[i].active == 0) {
            task = &server->tasks[i];
            break;
        }
    }
    if (task == NULL) {
        oc_mutex_unlock(&server->mutex);
        return 0;
    }
    if (task->started != 0) {
        oc_thread_join(task->thread);
        task->started = 0;
    }
    task->server = server;
    task->socket_handle = socket_handle;
    task->channel = *channel;
    task->session = *session;
    task->peer_index = peer_index;
    (void)snprintf(task->fingerprint, sizeof(task->fingerprint), "%s", fingerprint);
    task->active = 1;
    server->occupied[peer_index] = 1;
#if defined(_WIN32)
    task->thread = CreateThread(NULL, 0, oc_cluster_peer_main, task, 0, NULL);
    if (task->thread == NULL) {
        task->active = 0;
        server->occupied[peer_index] = 0;
        oc_mutex_unlock(&server->mutex);
        return 0;
    }
#else
    if (pthread_create(&task->thread, NULL, oc_cluster_peer_main, task) != 0) {
        task->active = 0;
        server->occupied[peer_index] = 0;
        oc_mutex_unlock(&server->mutex);
        return 0;
    }
#endif
    task->started = 1;
    channel->context = NULL;
    channel->session = NULL;
    oc_mutex_unlock(&server->mutex);
    return 1;
}

int opencloud_cluster_serve(
    const char *bind_host, const char *service,
    const char *identity_directory, const char *trust_path,
    const char *trusted_peer_bundle, const char *inventory_snapshot_path,
    uint64_t heartbeat_timeout_seconds,
    opencloud_cluster_continue_fn should_continue, void *context)
{
    oc_cluster_server server;
    opencloud_socket listener = OPENCLOUD_INVALID_SOCKET;
    int result = 1;
    size_t i;
    if (identity_directory == NULL || identity_directory[0] == '\0' ||
        trust_path == NULL || trust_path[0] == '\0' ||
        trusted_peer_bundle == NULL || trusted_peer_bundle[0] == '\0' ||
        inventory_snapshot_path == NULL || inventory_snapshot_path[0] == '\0' ||
        strcmp(trust_path, inventory_snapshot_path) == 0 ||
        should_continue == NULL || heartbeat_timeout_seconds == 0U ||
        heartbeat_timeout_seconds > 86400U)
        return 2;
    (void)memset(&server, 0, sizeof(server));
    if (opencloud_cluster_trust_load(trust_path, &server.registry) != OPENCLOUD_CLUSTER_OK ||
        server.registry.peer_count == 0U) {
        (void)fprintf(stderr, "Cannot load a non-empty cluster trust registry.\n");
        return 1;
    }
    {
        FILE *snapshot = fopen(inventory_snapshot_path, "r");
        if (snapshot != NULL) {
            (void)fclose(snapshot);
            if (opencloud_cluster_snapshot_load(inventory_snapshot_path,
                    &server.registry) != OPENCLOUD_CLUSTER_OK) {
                (void)fprintf(stderr, "Inventory snapshot is invalid or mismatched.\n");
                return 1;
            }
        } else if (errno != ENOENT) {
            (void)fprintf(stderr, "Cannot access inventory snapshot.\n");
            return 1;
        }
    }
    /* No peer is live across a coordinator process restart. Keep inventory as
     * last-known data but require a fresh authenticated JOIN from every worker. */
    opencloud_cluster_recover(&server.registry);
    oc_mutex_init(&server.mutex);
    server.heartbeat_timeout_seconds = heartbeat_timeout_seconds;
    server.snapshot_path = inventory_snapshot_path;
    server.should_continue = should_continue;
    server.callback_context = context;
    if (opencloud_tcp_listen(bind_host, service, 64, &listener) != OPENCLOUD_TCP_OK) {
        (void)fprintf(stderr, "Unable to bind cluster listener.\n");
        oc_mutex_destroy(&server.mutex);
        return 1;
    }
    (void)printf("Cluster coordinator listening for up to %u approved peers on %s.\n",
        (unsigned int)server.registry.peer_count, service);
    while (should_continue(context) != 0) {
        opencloud_socket accepted = OPENCLOUD_INVALID_SOCKET;
        opencloud_tls_channel channel = {0};
        opencloud_cluster_session session;
        char fingerprint[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
        size_t peer_index;
        const opencloud_cluster_peer *peer = NULL;
        {
            const opencloud_tcp_result accept_result =
                opencloud_tcp_accept_timeout(listener, &accepted, 1000U);
            if (accept_result == OPENCLOUD_TCP_TIMEOUT) {
                oc_mutex_lock(&server.mutex);
                opencloud_cluster_expire(&server.registry, monotonic_seconds(),
                                         heartbeat_timeout_seconds);
                oc_mutex_unlock(&server.mutex);
                continue;
            }
            if (accept_result != OPENCLOUD_TCP_OK) break;
        }
        (void)opencloud_tcp_set_io_timeout(accepted, 2000U);
        if (opencloud_tls_channel_accept_bundle(&channel, (intptr_t)accepted,
                identity_directory, trusted_peer_bundle, fingerprint,
                sizeof(fingerprint)) != OPENCLOUD_TRANSPORT_OK) {
            opencloud_tcp_close(accepted);
            continue;
        }
        if (opencloud_cluster_session_server_handshake(&channel, &session) !=
                OPENCLOUD_CLUSTER_SESSION_OK) {
            opencloud_tls_channel_close(&channel);
            opencloud_tcp_close(accepted);
            continue;
        }
        {
            const uint64_t timeout_ms = heartbeat_timeout_seconds * 1000U;
            const uint32_t bounded_timeout = timeout_ms > 86400000U ?
                86400000U : (uint32_t)timeout_ms;
            (void)opencloud_tcp_set_io_timeout(accepted, bounded_timeout);
        }
        oc_mutex_lock(&server.mutex);
        for (peer_index = 0U; peer_index < server.registry.peer_count; ++peer_index) {
            if (strcmp(server.registry.peers[peer_index].fingerprint, fingerprint) == 0) {
                peer = &server.registry.peers[peer_index];
                break;
            }
        }
        oc_mutex_unlock(&server.mutex);
        if (peer == NULL || !oc_cluster_start_task(&server, accepted, &channel,
                fingerprint, peer_index, &session)) {
            opencloud_tls_channel_close(&channel);
            opencloud_tcp_close(accepted);
        }
    }
    opencloud_tcp_close(listener);
    for (i = 0U; i < OPENCLOUD_CLUSTER_MAX_PEERS; ++i) {
        oc_mutex_lock(&server.mutex);
        if (server.tasks[i].active != 0)
            opencloud_tcp_interrupt(server.tasks[i].socket_handle);
        oc_mutex_unlock(&server.mutex);
    }
    for (i = 0U; i < OPENCLOUD_CLUSTER_MAX_PEERS; ++i) {
        if (server.tasks[i].started != 0) oc_thread_join(server.tasks[i].thread);
    }
    oc_mutex_destroy(&server.mutex);
    result = 0;
    return result;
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
            opencloud_cluster_session session;
            if (opencloud_cluster_session_server_handshake(&channel, &session) !=
                    OPENCLOUD_CLUSTER_SESSION_OK) {
                opencloud_tls_channel_close(&channel);
                opencloud_tcp_close(accepted);
                continue;
            }
            while (should_continue(context) != 0) {
                unsigned char wire_payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE + OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE];
                unsigned char payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE];
                size_t payload_length = 0U;
                opencloud_message message;
                if (opencloud_protocol_receive(&channel, &message, wire_payload,
                        sizeof(wire_payload)) != OPENCLOUD_TRANSPORT_OK ||
                    opencloud_cluster_session_decode(&session, wire_payload,
                        message.payload_length, payload, sizeof(payload),
                        &payload_length) != OPENCLOUD_CLUSTER_SESSION_OK)
                    break;
                message.payload_length = (uint32_t)payload_length;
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

static opencloud_cluster_result session_send_payload(
    opencloud_tls_channel *channel, opencloud_cluster_session *session,
    uint16_t message_type, const unsigned char *payload, size_t payload_length)
{
    unsigned char envelope[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE +
        OPENCLOUD_CLUSTER_SESSION_HEADER_SIZE];
    size_t envelope_length = 0U;
    if (payload_length > OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE ||
        opencloud_cluster_session_encode(session, payload, payload_length,
            envelope, sizeof(envelope), &envelope_length) !=
                OPENCLOUD_CLUSTER_SESSION_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    if (opencloud_protocol_send(channel, message_type, envelope,
            (uint32_t)envelope_length) != OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}

static opencloud_cluster_result send_cluster_event(
    opencloud_tls_channel *channel, opencloud_cluster_session *session,
    uint16_t message_type, const char *node_id, const char *fingerprint)
{
    opencloud_cluster_event event;
    unsigned char payload[OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE];
    (void)memset(&event, 0, sizeof(event));
    event.message_type = message_type;
    (void)snprintf(event.node_id, sizeof(event.node_id), "%s", node_id);
    (void)snprintf(event.fingerprint, sizeof(event.fingerprint), "%s", fingerprint);
    if (opencloud_cluster_event_encode(&event, payload, sizeof(payload)) !=
            OPENCLOUD_CLUSTER_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return session_send_payload(channel, session, message_type, payload, sizeof(payload));
}

static opencloud_cluster_result send_local_inventory(
    opencloud_tls_channel *channel, opencloud_cluster_session *session,
    const char *node_id, const char *fingerprint)
{
    const opencloud_platform_info platform = opencloud_get_platform_info();
    opencloud_cluster_inventory inventory;
    unsigned char payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE];
    (void)memset(&inventory, 0, sizeof(inventory));
    (void)snprintf(inventory.node_id, sizeof(inventory.node_id), "%s", node_id);
    (void)snprintf(inventory.fingerprint, sizeof(inventory.fingerprint), "%s", fingerprint);
    (void)snprintf(inventory.operating_system, sizeof(inventory.operating_system), "%s",
        platform.operating_system != NULL ? platform.operating_system : "unknown");
    (void)snprintf(inventory.architecture, sizeof(inventory.architecture), "%s",
        platform.architecture != NULL ? platform.architecture : "unknown");
    inventory.logical_cpu_count = platform.logical_cpu_count;
    inventory.memory_bytes = platform.physical_memory_bytes;
    if (opencloud_cluster_inventory_encode(&inventory, payload, sizeof(payload)) !=
            OPENCLOUD_CLUSTER_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return session_send_payload(channel, session, OPENCLOUD_MESSAGE_CLUSTER_INVENTORY,
        payload, sizeof(payload));
}

static int opencloud_cluster_agent_once(
    const char *host, const char *service,
    const char *identity_directory, const char *coordinator_certificate,
    const char *coordinator_fingerprint, const char *node_id,
    uint32_t heartbeat_interval_seconds,
    opencloud_cluster_continue_fn should_continue, void *context)
{
    opencloud_socket socket_handle = OPENCLOUD_INVALID_SOCKET;
    opencloud_tls_channel channel = {0};
    opencloud_cluster_session session;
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
    (void)opencloud_tcp_set_io_timeout(socket_handle, 5000U);
    if (opencloud_tls_channel_connect(&channel, (intptr_t)socket_handle,
            identity_directory, coordinator_certificate, coordinator_fingerprint) !=
            OPENCLOUD_TRANSPORT_OK) {
        (void)fprintf(stderr, "Coordinator TLS authentication failed.\n");
        goto cleanup;
    }
    if (opencloud_cluster_session_client_handshake(&channel, &session) !=
            OPENCLOUD_CLUSTER_SESSION_OK)
        goto cleanup;
    if (send_cluster_event(&channel, &session, OPENCLOUD_MESSAGE_CLUSTER_JOIN,
            node_id, own_fingerprint) != OPENCLOUD_CLUSTER_OK)
        goto cleanup;
    if (send_local_inventory(&channel, &session, node_id, own_fingerprint) != OPENCLOUD_CLUSTER_OK)
        goto cleanup;
    (void)printf("Joined cluster as '%s'.\n", node_id);
    {
        uint32_t heartbeat_elapsed = 0U;
        uint32_t inventory_elapsed = 0U;
        uint32_t inventory_interval = heartbeat_interval_seconds * 5U;
        if (inventory_interval > 3600U) inventory_interval = 3600U;
        while (should_continue(context) != 0) {
            sleep_one_second();
            if (should_continue(context) == 0) break;
            ++heartbeat_elapsed;
            ++inventory_elapsed;
            if (heartbeat_elapsed >= heartbeat_interval_seconds) {
                heartbeat_elapsed = 0U;
                if (send_cluster_event(&channel, &session,
                        OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT, node_id,
                        own_fingerprint) != OPENCLOUD_CLUSTER_OK)
                    goto cleanup;
            }
            if (inventory_elapsed >= inventory_interval) {
                inventory_elapsed = 0U;
                if (send_local_inventory(&channel, &session, node_id,
                        own_fingerprint) != OPENCLOUD_CLUSTER_OK)
                    goto cleanup;
            }
        }
    }
    (void)send_cluster_event(&channel, &session, OPENCLOUD_MESSAGE_CLUSTER_LEAVE,
        node_id, own_fingerprint);
    result = 0;
cleanup:
    opencloud_tls_channel_close(&channel);
    opencloud_tcp_close(socket_handle);
    return result;
}


int opencloud_cluster_agent_run(
    const char *host, const char *service,
    const char *identity_directory, const char *coordinator_certificate,
    const char *coordinator_fingerprint, const char *node_id,
    uint32_t heartbeat_interval_seconds,
    opencloud_cluster_continue_fn should_continue, void *context)
{
    unsigned int backoff = 1U;
    int result;
    if (should_continue == NULL) return 2;
    while (should_continue(context) != 0) {
        result = opencloud_cluster_agent_once(host, service, identity_directory,
            coordinator_certificate, coordinator_fingerprint, node_id,
            heartbeat_interval_seconds, should_continue, context);
        if (result == 0 || result == 2 || should_continue(context) == 0)
            return result;
        (void)fprintf(stderr, "Cluster connection lost; retrying in %u seconds.\n", backoff);
        {
            unsigned int elapsed;
            for (elapsed = 0U; elapsed < backoff &&
                 should_continue(context) != 0; ++elapsed)
                sleep_one_second();
        }
        if (backoff < 30U) {
            backoff *= 2U;
            if (backoff > 30U) backoff = 30U;
        }
    }
    return 0;
}
