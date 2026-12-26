#ifndef OPENCLOUD_WORKLOAD_SERVICE_H
#define OPENCLOUD_WORKLOAD_SERVICE_H

#include "opencloud/workload_manager.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_WORKLOAD_RPC_VERSION 1U

typedef enum opencloud_workload_rpc_operation {
    OPENCLOUD_WORKLOAD_RPC_SUBMIT = 1,
    OPENCLOUD_WORKLOAD_RPC_START,
    OPENCLOUD_WORKLOAD_RPC_STOP,
    OPENCLOUD_WORKLOAD_RPC_INSPECT,
    OPENCLOUD_WORKLOAD_RPC_LOGS,
    OPENCLOUD_WORKLOAD_RPC_LIST,
    OPENCLOUD_WORKLOAD_RPC_DELETE
} opencloud_workload_rpc_operation;

typedef struct opencloud_workload_rpc_request {
    char magic[8];
    uint32_t version;
    uint32_t operation;
    char workload_id[OPENCLOUD_WORKLOAD_ID_SIZE];
    opencloud_workload_spec spec;
} opencloud_workload_rpc_request;

typedef struct opencloud_workload_rpc_response {
    char magic[8];
    uint32_t version;
    uint32_t result;
    uint32_t record_count;
    opencloud_workload_record records[OPENCLOUD_WORKLOAD_MANAGER_CAPACITY];
} opencloud_workload_rpc_response;

typedef int (*opencloud_workload_service_continue_fn)(void *context);

/* Hosted supervisor. POSIX uses an owner-only Unix-domain socket and state
 * files. Windows uses a local named pipe (\\\\.\\pipe\\...) restricted by
 * DACL to the current user and LocalSystem, plus a state file owned by the current user. */
int opencloud_workload_supervisor_run(
    const char *socket_path, const char *state_path,
    opencloud_workload_service_continue_fn should_continue, void *context);
int opencloud_workload_client_call(
    const char *socket_path, const opencloud_workload_rpc_request *request,
    opencloud_workload_rpc_response *response);

#ifdef __cplusplus
}
#endif
#endif
