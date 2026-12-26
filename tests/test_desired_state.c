#include "opencloud/desired_state.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    opencloud_desired_workload desired;
    opencloud_workload_record observed;
    opencloud_reconcile_plan plan;
    opencloud_desired_workload_init(&desired);
    (void)snprintf(desired.deployment_id, sizeof(desired.deployment_id), "web-api");
    (void)snprintf(desired.target_node_id, sizeof(desired.target_node_id), "worker-01");
    (void)snprintf(desired.workload.workload_id, sizeof(desired.workload.workload_id), "web-api-v1");
    (void)snprintf(desired.workload.executable, sizeof(desired.workload.executable), "/usr/bin/true");
    assert(opencloud_desired_workload_validate(&desired) == OPENCLOUD_DESIRED_STATE_OK);
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", NULL, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_CREATE_AND_START);
    assert(plan.observed_state == OPENCLOUD_WORKLOAD_STATE_UNUSED);
    assert(plan.desired_generation == 1U);

    (void)memset(&observed, 0, sizeof(observed));
    observed.spec = desired.workload;
    observed.state = OPENCLOUD_WORKLOAD_STATE_ACCEPTED;
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", &observed, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_START);
    observed.state = OPENCLOUD_WORKLOAD_STATE_RUNNING;
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", &observed, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_NOOP);
    (void)snprintf(observed.spec.executable, sizeof(observed.spec.executable), "/usr/bin/false");
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", &observed, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_REPLACE_AND_START);
    observed.spec = desired.workload;
    observed.state = OPENCLOUD_WORKLOAD_STATE_EXITED;
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", &observed, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_REPLACE_AND_START);

    assert(opencloud_reconcile_evaluate(&desired, "worker-02", NULL, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_NOT_TARGETED);
    desired.desired_state = OPENCLOUD_DESIRED_WORKLOAD_STOPPED;
    observed.state = OPENCLOUD_WORKLOAD_STATE_RUNNING;
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", &observed, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_STOP);
    observed.state = OPENCLOUD_WORKLOAD_STATE_STOPPED;
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", &observed, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_NOOP);
    assert(opencloud_reconcile_evaluate(&desired, "worker-01", NULL, &plan) == OPENCLOUD_DESIRED_STATE_OK);
    assert(plan.action == OPENCLOUD_RECONCILE_NOOP);

    desired.version = 99U;
    assert(opencloud_desired_workload_validate(&desired) == OPENCLOUD_DESIRED_STATE_ERROR_VERSION);
    desired.version = OPENCLOUD_DESIRED_STATE_VERSION;
    desired.generation = 0U;
    assert(opencloud_desired_workload_validate(&desired) == OPENCLOUD_DESIRED_STATE_ERROR_INVALID);
    desired.generation = 2U;
    (void)puts("OpenCloud desired-state tests passed.");
    return 0;
}
