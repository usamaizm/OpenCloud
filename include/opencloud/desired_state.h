#ifndef OPENCLOUD_DESIRED_STATE_H
#define OPENCLOUD_DESIRED_STATE_H

#include "opencloud/workload_manager.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_DESIRED_STATE_VERSION 1U
#define OPENCLOUD_DEPLOYMENT_ID_SIZE 64U
#define OPENCLOUD_TARGET_NODE_ID_SIZE 64U

typedef enum opencloud_desired_workload_state {
    OPENCLOUD_DESIRED_WORKLOAD_RUNNING = 1,
    OPENCLOUD_DESIRED_WORKLOAD_STOPPED = 2
} opencloud_desired_workload_state;

typedef struct opencloud_desired_workload {
    uint32_t version;
    char deployment_id[OPENCLOUD_DEPLOYMENT_ID_SIZE];
    uint64_t generation;
    char target_node_id[OPENCLOUD_TARGET_NODE_ID_SIZE];
    opencloud_desired_workload_state desired_state;
    opencloud_workload_spec workload;
} opencloud_desired_workload;

typedef enum opencloud_reconcile_action {
    OPENCLOUD_RECONCILE_NOOP = 0,
    OPENCLOUD_RECONCILE_NOT_TARGETED,
    OPENCLOUD_RECONCILE_CREATE_AND_START,
    OPENCLOUD_RECONCILE_START,
    OPENCLOUD_RECONCILE_STOP,
    OPENCLOUD_RECONCILE_REPLACE_AND_START
} opencloud_reconcile_action;

typedef enum opencloud_desired_state_result {
    OPENCLOUD_DESIRED_STATE_OK = 0,
    OPENCLOUD_DESIRED_STATE_ERROR_ARGUMENT,
    OPENCLOUD_DESIRED_STATE_ERROR_VERSION,
    OPENCLOUD_DESIRED_STATE_ERROR_INVALID
} opencloud_desired_state_result;

typedef struct opencloud_reconcile_plan {
    opencloud_reconcile_action action;
    opencloud_workload_state observed_state;
    uint64_t desired_generation;
} opencloud_reconcile_plan;

void opencloud_desired_workload_init(opencloud_desired_workload *desired);
opencloud_desired_state_result opencloud_desired_workload_validate(
    const opencloud_desired_workload *desired);
/* Pure dry-run comparison. observed may be NULL when no local record exists.
 * This function never changes manager state or executes the returned action. */
opencloud_desired_state_result opencloud_reconcile_evaluate(
    const opencloud_desired_workload *desired, const char *local_node_id,
    const opencloud_workload_record *observed, opencloud_reconcile_plan *plan);
const char *opencloud_reconcile_action_name(opencloud_reconcile_action action);

#ifdef __cplusplus
}
#endif
#endif
