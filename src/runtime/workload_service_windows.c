#include "opencloud/workload_service.h"

int opencloud_workload_supervisor_run(const char *socket_path, const char *state_path,
    opencloud_workload_service_continue_fn should_continue, void *context)
{
    (void)socket_path; (void)state_path; (void)should_continue; (void)context;
    return 2;
}
int opencloud_workload_client_call(const char *socket_path,
    const opencloud_workload_rpc_request *request, opencloud_workload_rpc_response *response)
{
    (void)socket_path; (void)request; (void)response;
    return -1;
}
