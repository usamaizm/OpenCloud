#define _POSIX_C_SOURCE 200809L
#include "opencloud/cluster.h"
#include "opencloud/cluster_service.h"
#include "opencloud/identity.h"
#include "opencloud/tcp.h"

#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static atomic_int server_running = 1;
static atomic_int agents_running = 1;

typedef struct server_args {
    const char *port;
    const char *identity;
    const char *trust;
    const char *bundle;
    const char *snapshot;
    int result;
} server_args;

typedef struct agent_args {
    const char *id;
    const char *identity;
    const char *port;
    const char *coordinator_cert;
    const char *coordinator_fp;
    int result;
} agent_args;

static int server_should_continue(void *context)
{
    (void)context;
    return atomic_load(&server_running) != 0;
}

static int agent_should_continue(void *context)
{
    (void)context;
    return atomic_load(&agents_running) != 0;
}

static void pause_ms(long milliseconds)
{
    struct timespec delay;
    delay.tv_sec = milliseconds / 1000L;
    delay.tv_nsec = (milliseconds % 1000L) * 1000000L;
    (void)nanosleep(&delay, NULL);
}

static void append_file(FILE *output, const char *path)
{
    FILE *input = fopen(path, "rb");
    char buffer[4096];
    size_t count;
    assert(input != NULL);
    while ((count = fread(buffer, 1U, sizeof(buffer), input)) > 0U)
        assert(fwrite(buffer, 1U, count, output) == count);
    assert(ferror(input) == 0);
    (void)fclose(input);
}

static void *server_main(void *opaque)
{
    server_args *args = (server_args *)opaque;
    args->result = opencloud_cluster_serve("127.0.0.1", args->port,
        args->identity, args->trust, args->bundle, args->snapshot,
        8U, server_should_continue, NULL);
    return NULL;
}

static void *agent_main(void *opaque)
{
    agent_args *args = (agent_args *)opaque;
    args->result = opencloud_cluster_agent_run("127.0.0.1", args->port,
        args->identity, args->coordinator_cert, args->coordinator_fp,
        args->id, 1U, agent_should_continue, NULL);
    return NULL;
}

int main(void)
{
    const char *coordinator_dir = "oc-cluster-coordinator";
    const char *worker_a_dir = "oc-cluster-worker-a";
    const char *worker_b_dir = "oc-cluster-worker-b";
    const char *trust_path = "oc-cluster-trust.db";
    const char *bundle_path = "oc-cluster-peers.pem";
    const char *snapshot_path = "oc-cluster-inventory.db";
    char coordinator_fp[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    char worker_a_fp[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    char worker_b_fp[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    char port[16];
    opencloud_cluster trust;
    opencloud_socket probe = OPENCLOUD_INVALID_SOCKET;
    uint16_t selected_port;
    FILE *bundle;
    pthread_t server_thread;
    pthread_t worker_a_thread;
    pthread_t worker_b_thread;
    server_args server;
    agent_args worker_a;
    agent_args worker_b;
    opencloud_cluster restored;
    struct stat snapshot_metadata;
    time_t refresh_window_start;

    (void)mkdir(coordinator_dir, 0700);
    (void)mkdir(worker_a_dir, 0700);
    (void)mkdir(worker_b_dir, 0700);
    assert(opencloud_identity_create(coordinator_dir, "coordinator") == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_create(worker_a_dir, "worker-a") == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_create(worker_b_dir, "worker-b") == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_fingerprint(coordinator_dir, coordinator_fp,
        sizeof(coordinator_fp)) == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_fingerprint(worker_a_dir, worker_a_fp,
        sizeof(worker_a_fp)) == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_fingerprint(worker_b_dir, worker_b_fp,
        sizeof(worker_b_fp)) == OPENCLOUD_IDENTITY_OK);

    opencloud_cluster_init(&trust);
    assert(opencloud_cluster_approve_peer(&trust, "worker-a", worker_a_fp) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_approve_peer(&trust, "worker-b", worker_b_fp) == OPENCLOUD_CLUSTER_OK);
    (void)remove(trust_path);
    (void)remove("oc-cluster-trust.db.tmp");
    assert(opencloud_cluster_trust_save(trust_path, &trust) == OPENCLOUD_CLUSTER_OK);

    bundle = fopen(bundle_path, "wb");
    assert(bundle != NULL);
    append_file(bundle, "oc-cluster-worker-a/node-cert.pem");
    append_file(bundle, "oc-cluster-worker-b/node-cert.pem");
    (void)fclose(bundle);

    assert(opencloud_tcp_listen("127.0.0.1", "0", 4, &probe) == OPENCLOUD_TCP_OK);
    selected_port = opencloud_tcp_bound_port(probe);
    assert(selected_port != 0U);
    opencloud_tcp_close(probe);
    (void)snprintf(port, sizeof(port), "%u", (unsigned int)selected_port);

    server.port = port;
    server.identity = coordinator_dir;
    server.trust = trust_path;
    server.bundle = bundle_path;
    server.snapshot = snapshot_path;
    server.result = -1;
    atomic_store(&server_running, 1);
    atomic_store(&agents_running, 1);
    assert(pthread_create(&server_thread, NULL, server_main, &server) == 0);
    pause_ms(250L);

    worker_a.id = "worker-a";
    worker_a.identity = worker_a_dir;
    worker_a.port = port;
    worker_a.coordinator_cert = "oc-cluster-coordinator/node-cert.pem";
    worker_a.coordinator_fp = coordinator_fp;
    worker_a.result = -1;
    worker_b.id = "worker-b";
    worker_b.identity = worker_b_dir;
    worker_b.port = port;
    worker_b.coordinator_cert = "oc-cluster-coordinator/node-cert.pem";
    worker_b.coordinator_fp = coordinator_fp;
    worker_b.result = -1;
    assert(pthread_create(&worker_a_thread, NULL, agent_main, &worker_a) == 0);
    assert(pthread_create(&worker_b_thread, NULL, agent_main, &worker_b) == 0);
    pause_ms(1000L);
    refresh_window_start = time(NULL);
    pause_ms(5500L);

    /* Simulate coordinator process loss while agents remain active. The new
     * coordinator must load trust/inventory, reset volatile leases, and accept
     * fresh TLS sessions after the agents' reconnect backoff. */
    atomic_store(&server_running, 0);
    assert(pthread_join(server_thread, NULL) == 0);
    assert(server.result == 0);
    server.result = -1;
    atomic_store(&server_running, 1);
    assert(pthread_create(&server_thread, NULL, server_main, &server) == 0);
    pause_ms(3000L);

    atomic_store(&agents_running, 0);
    atomic_store(&server_running, 0);
    assert(pthread_join(worker_a_thread, NULL) == 0);
    assert(pthread_join(worker_b_thread, NULL) == 0);
    assert(worker_a.result == 0);
    assert(worker_b.result == 0);
    assert(pthread_join(server_thread, NULL) == 0);
    assert(server.result == 0);

    opencloud_cluster_init(&restored);
    assert(opencloud_cluster_trust_load(trust_path, &restored) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_snapshot_load(snapshot_path, &restored) == OPENCLOUD_CLUSTER_OK);
    assert(restored.peer_count == 2U);
    assert(stat(snapshot_path, &snapshot_metadata) == 0);
    assert(snapshot_metadata.st_mtime >= refresh_window_start + 3);
    assert(opencloud_cluster_find(&restored, "worker-a")->operating_system[0] != '\0');
    assert(opencloud_cluster_find(&restored, "worker-b")->operating_system[0] != '\0');

    (void)remove(trust_path);
    (void)remove(bundle_path);
    (void)remove(snapshot_path);
    (void)remove("oc-cluster-inventory.db.tmp");
    (void)remove("oc-cluster-trust.db.tmp");
    (void)remove("oc-cluster-coordinator/node-key.pem");
    (void)remove("oc-cluster-coordinator/node-cert.pem");
    (void)remove("oc-cluster-worker-a/node-key.pem");
    (void)remove("oc-cluster-worker-a/node-cert.pem");
    (void)remove("oc-cluster-worker-b/node-key.pem");
    (void)remove("oc-cluster-worker-b/node-cert.pem");
    (void)rmdir(coordinator_dir);
    (void)rmdir(worker_a_dir);
    (void)rmdir(worker_b_dir);
    (void)puts("OpenCloud concurrent cluster service test passed.");
    return 0;
}
