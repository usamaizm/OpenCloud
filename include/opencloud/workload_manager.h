#ifndef OPENCLOUD_WORKLOAD_MANAGER_H
#define OPENCLOUD_WORKLOAD_MANAGER_H

#include "opencloud/workload.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_WORKLOAD_MANAGER_CAPACITY 64U
#define OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY 4096U

typedef enum opencloud_workload_state {
    OPENCLOUD_WORKLOAD_STATE_UNUSED = 0,
    OPENCLOUD_WORKLOAD_STATE_ACCEPTED,
    OPENCLOUD_WORKLOAD_STATE_RUNNING,
    OPENCLOUD_WORKLOAD_STATE_EXITED,
    OPENCLOUD_WORKLOAD_STATE_FAILED,
    OPENCLOUD_WORKLOAD_STATE_STOPPED
} opencloud_workload_state;

typedef enum opencloud_workload_manager_result {
    OPENCLOUD_WORKLOAD_MANAGER_OK = 0,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_ARGUMENT,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_EXISTS,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_CAPACITY,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_BACKEND,
    OPENCLOUD_WORKLOAD_MANAGER_ERROR_OUTPUT
} opencloud_workload_manager_result;

typedef struct opencloud_workload_record {
    opencloud_workload_spec spec;
    opencloud_workload_process process;
    opencloud_workload_state state;
    int exit_code;
    uint64_t submitted_at;
    uint64_t started_at;
    uint64_t finished_at;
    char output[OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY];
    size_t output_size;
    int output_truncated;
} opencloud_workload_record;

/* The manager is an in-memory, single-owner registry. Callers must serialize
 * access. Timestamps are caller-supplied monotonic seconds, not wall-clock time.
 * Records remain until explicitly deleted or manager reinitialization; capacity is fixed.
 */
typedef struct opencloud_workload_manager {
    opencloud_workload_record records[OPENCLOUD_WORKLOAD_MANAGER_CAPACITY];
    size_t count;
} opencloud_workload_manager;

void opencloud_workload_manager_init(opencloud_workload_manager *manager);
opencloud_workload_manager_result opencloud_workload_manager_submit(
    opencloud_workload_manager *manager, const opencloud_workload_spec *spec,
    uint64_t now_seconds);
/* Remove a terminal or accepted workload and reclaim its registry slot.
 * Running workloads must be stopped explicitly before deletion. */
opencloud_workload_manager_result opencloud_workload_manager_delete(
    opencloud_workload_manager *manager, const char *workload_id);

opencloud_workload_manager_result opencloud_workload_manager_start(
    opencloud_workload_manager *manager, const char *workload_id,
    uint64_t now_seconds);
opencloud_workload_manager_result opencloud_workload_manager_refresh(
    opencloud_workload_manager *manager, const char *workload_id,
    uint64_t now_seconds);
opencloud_workload_manager_result opencloud_workload_manager_stop(
    opencloud_workload_manager *manager, const char *workload_id,
    uint64_t now_seconds);
opencloud_workload_manager_result opencloud_workload_manager_collect_output(opencloud_workload_manager *manager, const char *workload_id);
const opencloud_workload_record *opencloud_workload_manager_find(
    const opencloud_workload_manager *manager, const char *workload_id);
const char *opencloud_workload_state_name(opencloud_workload_state state);
const char *opencloud_workload_manager_result_name(opencloud_workload_manager_result result);

#ifdef __cplusplus
}
#endif
#endif
