#define _DARWIN_C_SOURCE 1
#define _POSIX_C_SOURCE 200809L
#include "opencloud/workload_service.h"

#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>

typedef struct service_context {
    const char *socket_path;
    const char *state_path;
    atomic_int running;
    int result;
} service_context;

static int keep_running(void *context)
{
    return atomic_load(&((service_context *)context)->running) != 0;
}

static void *service_thread(void *context)
{
    service_context *service = (service_context *)context;
    service->result = opencloud_workload_supervisor_run(
        service->socket_path, service->state_path, keep_running, service);
    return NULL;
}

static void request_init(opencloud_workload_rpc_request *request,
                         opencloud_workload_rpc_operation operation)
{
    (void)memset(request, 0, sizeof(*request));
    (void)memcpy(request->magic, "OCLDWR1", 8U);
    request->version = OPENCLOUD_WORKLOAD_RPC_VERSION;
    request->operation = (uint32_t)operation;
}

int main(void)
{
    char directory[] = "/tmp/opencloud-workload-XXXXXX";
    char socket_path[256];
    char state_path[256];
    service_context service;
    pthread_t thread;
    opencloud_workload_rpc_request request;
    opencloud_workload_rpc_response *response;
    struct timespec delay = {0, 50000000L};
    unsigned int attempt;
    int connected = 0;

    assert(mkdtemp(directory) != NULL);
    (void)snprintf(socket_path, sizeof(socket_path), "%s/control.sock", directory);
    (void)snprintf(state_path, sizeof(state_path), "%s/workloads.state", directory);
    {
        struct sockaddr_un stale_address;
        int stale_socket = socket(AF_UNIX, SOCK_STREAM, 0);
        assert(stale_socket >= 0);
        (void)memset(&stale_address, 0, sizeof(stale_address));
        stale_address.sun_family = AF_UNIX;
        (void)snprintf(stale_address.sun_path, sizeof(stale_address.sun_path), "%s", socket_path);
        assert(bind(stale_socket, (struct sockaddr *)&stale_address, sizeof(stale_address)) == 0);
        assert(chmod(socket_path, 0600) == 0);
        close(stale_socket);
    }
    (void)memset(&service, 0, sizeof(service));
    service.socket_path = socket_path;
    service.state_path = state_path;
    atomic_init(&service.running, 1);
    response = (opencloud_workload_rpc_response *)calloc(1U, sizeof(*response));
    assert(response != NULL);

    assert(pthread_create(&thread, NULL, service_thread, &service) == 0);
    request_init(&request, OPENCLOUD_WORKLOAD_RPC_LIST);
    for (attempt = 0U; attempt < 100U; ++attempt) {
        if (opencloud_workload_client_call(socket_path, &request, response) == 0) {
            connected = 1;
            break;
        }
        (void)nanosleep(&delay, NULL);
    }
    assert(connected);

    request_init(&request, OPENCLOUD_WORKLOAD_RPC_SUBMIT);
    opencloud_workload_spec_init(&request.spec);
    (void)snprintf(request.spec.workload_id, sizeof(request.spec.workload_id), "persisted-task");
    (void)snprintf(request.spec.executable, sizeof(request.spec.executable), "/usr/bin/printf");
    request.spec.argument_count = 1U;
    (void)snprintf(request.spec.arguments[0], sizeof(request.spec.arguments[0]), "durable-output");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);

    request_init(&request, OPENCLOUD_WORKLOAD_RPC_START);
    (void)snprintf(request.workload_id, sizeof(request.workload_id), "persisted-task");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);

    request_init(&request, OPENCLOUD_WORKLOAD_RPC_INSPECT);
    (void)snprintf(request.workload_id, sizeof(request.workload_id), "persisted-task");
    for (attempt = 0U; attempt < 100U; ++attempt) {
        assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
        assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);
        if (response->records[0].state == OPENCLOUD_WORKLOAD_STATE_EXITED) break;
        (void)nanosleep(&delay, NULL);
    }
    assert(response->records[0].state == OPENCLOUD_WORKLOAD_STATE_EXITED);
    assert(response->records[0].output_size == strlen("durable-output"));
    assert(memcmp(response->records[0].output, "durable-output",
                  response->records[0].output_size) == 0);

    request_init(&request, OPENCLOUD_WORKLOAD_RPC_SUBMIT);
    opencloud_workload_spec_init(&request.spec);
    (void)snprintf(request.spec.workload_id, sizeof(request.spec.workload_id), "delete-task");
    (void)snprintf(request.spec.executable, sizeof(request.spec.executable), "/usr/bin/true");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);
    request_init(&request, OPENCLOUD_WORKLOAD_RPC_DELETE);
    (void)snprintf(request.workload_id, sizeof(request.workload_id), "delete-task");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);

    request_init(&request, OPENCLOUD_WORKLOAD_RPC_SUBMIT);
    opencloud_workload_spec_init(&request.spec);
    (void)snprintf(request.spec.workload_id, sizeof(request.spec.workload_id), "shutdown-task");
    (void)snprintf(request.spec.executable, sizeof(request.spec.executable), "/usr/bin/sleep");
    request.spec.argument_count = 1U;
    (void)snprintf(request.spec.arguments[0], sizeof(request.spec.arguments[0]), "30");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);
    request_init(&request, OPENCLOUD_WORKLOAD_RPC_START);
    (void)snprintf(request.workload_id, sizeof(request.workload_id), "shutdown-task");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);

    atomic_store(&service.running, 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(service.result == 0);
    atomic_store(&service.running, 1);
    request_init(&request, OPENCLOUD_WORKLOAD_RPC_INSPECT);
    (void)snprintf(request.workload_id, sizeof(request.workload_id), "persisted-task");
    assert(pthread_create(&thread, NULL, service_thread, &service) == 0);
    connected = 0;
    for (attempt = 0U; attempt < 100U; ++attempt) {
        if (opencloud_workload_client_call(socket_path, &request, response) == 0) {
            connected = 1;
            break;
        }
        (void)nanosleep(&delay, NULL);
    }
    assert(connected);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(response->record_count == 1U);
    assert(response->records[0].state == OPENCLOUD_WORKLOAD_STATE_EXITED);
    assert(response->records[0].output_size == strlen("durable-output"));
    request_init(&request, OPENCLOUD_WORKLOAD_RPC_INSPECT);
    (void)snprintf(request.workload_id, sizeof(request.workload_id), "shutdown-task");
    assert(opencloud_workload_client_call(socket_path, &request, response) == 0);
    assert(response->result == OPENCLOUD_WORKLOAD_MANAGER_OK);
    if (response->records[0].state != OPENCLOUD_WORKLOAD_STATE_STOPPED) {
        (void)fprintf(stderr, "shutdown-task restored state=%s exit_code=%d\\n",
            opencloud_workload_state_name(response->records[0].state),
            response->records[0].exit_code);
        (void)fflush(stderr);
    }
    assert(response->records[0].state == OPENCLOUD_WORKLOAD_STATE_STOPPED);

    atomic_store(&service.running, 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(service.result == 0);
    {
        unsigned char header[24];
        int state_fd = open(state_path, O_RDONLY);
        assert(state_fd >= 0);
        assert(read(state_fd, header, sizeof(header)) == (ssize_t)sizeof(header));
        close(state_fd);
        assert(memcmp(header, "OCLDWS2", 8U) == 0);
        assert(header[8] == 2U && header[9] == 0U &&
               header[10] == 0U && header[11] == 0U);
        assert(header[16] == 0x7cU && header[17] == 0x24U &&
               header[18] == 0U && header[19] == 0U);
        {
            unsigned char first_record[9340];
            unsigned char second_record[9340];
            state_fd = open(state_path, O_RDWR);
            assert(state_fd >= 0);
            assert(lseek(state_fd, 24, SEEK_SET) == 24);
            assert(read(state_fd, first_record, sizeof(first_record)) ==
                   (ssize_t)sizeof(first_record));
            assert(read(state_fd, second_record, sizeof(second_record)) ==
                   (ssize_t)sizeof(second_record));
            assert(lseek(state_fd, 24 + 9340, SEEK_SET) == 24 + 9340);
            assert(write(state_fd, first_record, sizeof(first_record)) ==
                   (ssize_t)sizeof(first_record));
            close(state_fd);
            /* Duplicate workload IDs in a valid-length snapshot are invalid. */
            assert(opencloud_workload_supervisor_run(
                socket_path, state_path, keep_running, &service) == 1);
            state_fd = open(state_path, O_WRONLY);
            assert(state_fd >= 0);
            assert(lseek(state_fd, 24 + 9340, SEEK_SET) == 24 + 9340);
            assert(write(state_fd, second_record, sizeof(second_record)) ==
                   (ssize_t)sizeof(second_record));
            close(state_fd);
        }
        state_fd = open(state_path, O_WRONLY | O_APPEND);
        assert(state_fd >= 0);
        assert(write(state_fd, "x", 1U) == 1);
        close(state_fd);
        /* The loader must reject trailing bytes instead of accepting a
         * partially understood or extended snapshot. */
        assert(opencloud_workload_supervisor_run(
            socket_path, state_path, keep_running, &service) == 1);
    }
    free(response);
    (void)unlink(state_path);
    { char lock_path[300]; (void)snprintf(lock_path, sizeof(lock_path), "%s.lock", state_path); (void)unlink(lock_path); }
    (void)rmdir(directory);
    (void)puts("OpenCloud workload supervisor tests passed.");
    return 0;
}
