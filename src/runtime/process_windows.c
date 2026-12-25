#include "opencloud/workload.h"

/* The workload contract is portable. A Windows CreateProcess backend is not yet
 * implemented; do not silently substitute cmd.exe or PowerShell execution. */
opencloud_workload_result opencloud_workload_start(
    const opencloud_workload_spec *spec, opencloud_workload_process *process)
{
    (void)spec;
    if (process == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    return OPENCLOUD_WORKLOAD_ERROR_UNSUPPORTED;
}
opencloud_workload_result opencloud_workload_poll(
    opencloud_workload_process *process, int *running, int *exit_code)
{
    (void)process; (void)running; (void)exit_code;
    return OPENCLOUD_WORKLOAD_ERROR_UNSUPPORTED;
}
opencloud_workload_result opencloud_workload_stop(opencloud_workload_process *process)
{
    (void)process;
    return OPENCLOUD_WORKLOAD_ERROR_UNSUPPORTED;
}

opencloud_workload_result opencloud_workload_read_output(opencloud_workload_process *p,void *b,size_t c,size_t *n){(void)p;(void)b;(void)c;if(!n)return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;*n=0;return OPENCLOUD_WORKLOAD_ERROR_UNSUPPORTED;}
