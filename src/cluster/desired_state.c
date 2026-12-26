#include "opencloud/desired_state.h"

#include <string.h>

static int valid_identifier(const char *value, size_t capacity)
{
    size_t i;
    if (value == NULL || memchr(value, '\0', capacity) == NULL || value[0] == '\0')
        return 0;
    for (i = 0U; value[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)value[i];
        if (!((c >= (unsigned char)'a' && c <= (unsigned char)'z') ||
              (c >= (unsigned char)'A' && c <= (unsigned char)'Z') ||
              (c >= (unsigned char)'0' && c <= (unsigned char)'9') ||
              c == (unsigned char)'-' || c == (unsigned char)'_' ||
              c == (unsigned char)'.')) return 0;
    }
    return 1;
}

static int valid_identifier_string(const char *value, size_t maximum)
{
    size_t i;
    if (value == NULL || value[0] == '\0') return 0;
    for (i = 0U; i < maximum && value[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)value[i];
        if (!((c >= (unsigned char)'a' && c <= (unsigned char)'z') ||
              (c >= (unsigned char)'A' && c <= (unsigned char)'Z') ||
              (c >= (unsigned char)'0' && c <= (unsigned char)'9') ||
              c == (unsigned char)'-' || c == (unsigned char)'_' ||
              c == (unsigned char)'.')) return 0;
    }
    return i < maximum && value[i] == '\0';
}

static int workload_specs_equal(const opencloud_workload_spec *left,
                                const opencloud_workload_spec *right)
{
    uint32_t i;
    if (left->version != right->version ||
        strcmp(left->workload_id, right->workload_id) != 0 ||
        strcmp(left->executable, right->executable) != 0 ||
        strcmp(left->working_directory, right->working_directory) != 0 ||
        left->argument_count != right->argument_count ||
        left->cpu_time_limit_seconds != right->cpu_time_limit_seconds ||
        left->memory_limit_bytes != right->memory_limit_bytes)
        return 0;
    for (i = 0U; i < left->argument_count; ++i) {
        if (strcmp(left->arguments[i], right->arguments[i]) != 0) return 0;
    }
    return 1;
}

void opencloud_desired_workload_init(opencloud_desired_workload *desired)
{
    if (desired == NULL) return;
    (void)memset(desired, 0, sizeof(*desired));
    desired->version = OPENCLOUD_DESIRED_STATE_VERSION;
    desired->generation = 1U;
    desired->desired_state = OPENCLOUD_DESIRED_WORKLOAD_RUNNING;
    opencloud_workload_spec_init(&desired->workload);
}

opencloud_desired_state_result opencloud_desired_workload_validate(
    const opencloud_desired_workload *desired)
{
    if (desired == NULL) return OPENCLOUD_DESIRED_STATE_ERROR_ARGUMENT;
    if (desired->version != OPENCLOUD_DESIRED_STATE_VERSION)
        return OPENCLOUD_DESIRED_STATE_ERROR_VERSION;
    if (!valid_identifier(desired->deployment_id, sizeof(desired->deployment_id)) ||
        desired->generation == 0U ||
        !valid_identifier(desired->target_node_id, sizeof(desired->target_node_id)) ||
        (desired->desired_state != OPENCLOUD_DESIRED_WORKLOAD_RUNNING &&
         desired->desired_state != OPENCLOUD_DESIRED_WORKLOAD_STOPPED) ||
        opencloud_workload_validate(&desired->workload) != OPENCLOUD_WORKLOAD_OK)
        return OPENCLOUD_DESIRED_STATE_ERROR_INVALID;
    return OPENCLOUD_DESIRED_STATE_OK;
}

opencloud_desired_state_result opencloud_reconcile_evaluate(
    const opencloud_desired_workload *desired, const char *local_node_id,
    const opencloud_workload_record *observed, opencloud_reconcile_plan *plan)
{
    opencloud_workload_state state = OPENCLOUD_WORKLOAD_STATE_UNUSED;
    int specification_matches = 1;
    if (desired == NULL || local_node_id == NULL || plan == NULL)
        return OPENCLOUD_DESIRED_STATE_ERROR_ARGUMENT;
    {
        const opencloud_desired_state_result validation =
            opencloud_desired_workload_validate(desired);
        if (validation != OPENCLOUD_DESIRED_STATE_OK) return validation;
    }
    if (!valid_identifier_string(local_node_id, OPENCLOUD_TARGET_NODE_ID_SIZE))
        return OPENCLOUD_DESIRED_STATE_ERROR_ARGUMENT;
    if (observed != NULL) {
        if (opencloud_workload_validate(&observed->spec) != OPENCLOUD_WORKLOAD_OK ||
            strcmp(observed->spec.workload_id, desired->workload.workload_id) != 0 ||
            observed->state < OPENCLOUD_WORKLOAD_STATE_ACCEPTED ||
            observed->state > OPENCLOUD_WORKLOAD_STATE_STOPPED)
            return OPENCLOUD_DESIRED_STATE_ERROR_INVALID;
        state = observed->state;
        specification_matches = workload_specs_equal(&desired->workload, &observed->spec);
    }
    plan->desired_generation = desired->generation;
    plan->observed_state = state;
    if (strcmp(local_node_id, desired->target_node_id) != 0) {
        plan->action = OPENCLOUD_RECONCILE_NOT_TARGETED;
        return OPENCLOUD_DESIRED_STATE_OK;
    }
    if (desired->desired_state == OPENCLOUD_DESIRED_WORKLOAD_RUNNING) {
        if (observed == NULL) plan->action = OPENCLOUD_RECONCILE_CREATE_AND_START;
        else if (specification_matches == 0)
            plan->action = OPENCLOUD_RECONCILE_REPLACE_AND_START;
        else if (state == OPENCLOUD_WORKLOAD_STATE_ACCEPTED)
            plan->action = OPENCLOUD_RECONCILE_START;
        else if (state == OPENCLOUD_WORKLOAD_STATE_RUNNING)
            plan->action = OPENCLOUD_RECONCILE_NOOP;
        else plan->action = OPENCLOUD_RECONCILE_REPLACE_AND_START;
    } else {
        if (observed == NULL || state == OPENCLOUD_WORKLOAD_STATE_EXITED ||
            state == OPENCLOUD_WORKLOAD_STATE_FAILED ||
            state == OPENCLOUD_WORKLOAD_STATE_STOPPED)
            plan->action = OPENCLOUD_RECONCILE_NOOP;
        else plan->action = OPENCLOUD_RECONCILE_STOP;
    }
    return OPENCLOUD_DESIRED_STATE_OK;
}

const char *opencloud_reconcile_action_name(opencloud_reconcile_action action)
{
    switch (action) {
    case OPENCLOUD_RECONCILE_NOOP: return "no-op";
    case OPENCLOUD_RECONCILE_NOT_TARGETED: return "not-targeted";
    case OPENCLOUD_RECONCILE_CREATE_AND_START: return "create-and-start";
    case OPENCLOUD_RECONCILE_START: return "start";
    case OPENCLOUD_RECONCILE_STOP: return "stop";
    case OPENCLOUD_RECONCILE_REPLACE_AND_START: return "replace-and-start";
    default: return "unknown";
    }
}
