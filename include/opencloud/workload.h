#ifndef OPENCLOUD_WORKLOAD_H
#define OPENCLOUD_WORKLOAD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_WORKLOAD_SPEC_VERSION 1U
#define OPENCLOUD_WORKLOAD_ID_SIZE 64U
#define OPENCLOUD_WORKLOAD_PATH_SIZE 512U
#define OPENCLOUD_WORKLOAD_MAX_ARGS 16U
#define OPENCLOUD_WORKLOAD_ARG_SIZE 256U

typedef enum opencloud_workload_result {
    OPENCLOUD_WORKLOAD_OK = 0,
    OPENCLOUD_WORKLOAD_ERROR_ARGUMENT,
    OPENCLOUD_WORKLOAD_ERROR_VERSION,
    OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC,
    OPENCLOUD_WORKLOAD_ERROR_UNSUPPORTED,
    OPENCLOUD_WORKLOAD_ERROR_SYSTEM
} opencloud_workload_result;

/* Version 1 launches one absolute executable path with an argv vector, never a shell.
 * Zero resource limits mean "not configured"; POSIX uses rlimits and Windows uses
 * Job Object process-time and process-memory limits.
 * POSIX children inherit stdin; the current Windows backend supplies no stdin
 * handle. stdout and stderr are merged into a nonblocking capture pipe. The child
 * receives a minimal fixed environment.
 */
typedef struct opencloud_workload_spec {
    uint32_t version;
    char workload_id[OPENCLOUD_WORKLOAD_ID_SIZE];
    char executable[OPENCLOUD_WORKLOAD_PATH_SIZE];
    char working_directory[OPENCLOUD_WORKLOAD_PATH_SIZE];
    uint32_t argument_count;
    char arguments[OPENCLOUD_WORKLOAD_MAX_ARGS][OPENCLOUD_WORKLOAD_ARG_SIZE];
    uint32_t cpu_time_limit_seconds;
    uint64_t memory_limit_bytes;
} opencloud_workload_spec;

typedef struct opencloud_workload_process {
    int64_t native_id;
    int active;
    int64_t output_handle;
    int64_t process_handle;
    int64_t job_handle;
} opencloud_workload_process;

void opencloud_workload_spec_init(opencloud_workload_spec *spec);
opencloud_workload_result opencloud_workload_validate(const opencloud_workload_spec *spec);
opencloud_workload_result opencloud_workload_start(
    const opencloud_workload_spec *spec, opencloud_workload_process *process);
/* Returns OK and sets *running to zero after the child exits. */
opencloud_workload_result opencloud_workload_poll(
    opencloud_workload_process *process, int *running, int *exit_code);
/* Sends a graceful termination request, then force-kills after a bounded grace period. */
opencloud_workload_result opencloud_workload_stop(opencloud_workload_process *process);
/* Drain captured stdout/stderr without blocking. A zero-byte read may mean no
 * data is currently available or EOF; call again after the child exits to drain EOF. */
opencloud_workload_result opencloud_workload_read_output(opencloud_workload_process *process, void *buffer, size_t capacity, size_t *received);
const char *opencloud_workload_result_name(opencloud_workload_result result);

#ifdef __cplusplus
}
#endif
#endif
