#define _POSIX_C_SOURCE 200809L
#include "opencloud/workload_manager.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int main(void)
{
    opencloud_workload_manager manager;
    opencloud_workload_spec spec;
    const opencloud_workload_record *record;
    struct timespec delay = {0, 10000000L};
    unsigned int attempts;

    opencloud_workload_manager_init(&manager);
    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "managed-true");
    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/true");
    assert(opencloud_workload_manager_submit(&manager, &spec, 10U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_submit(&manager, &spec, 11U) == OPENCLOUD_WORKLOAD_MANAGER_ERROR_EXISTS);
    record = opencloud_workload_manager_find(&manager, "managed-true");
    assert(record != NULL && record->state == OPENCLOUD_WORKLOAD_STATE_ACCEPTED);
    assert(record->submitted_at == 10U);
    assert(opencloud_workload_manager_start(&manager, "missing", 12U) == OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND);
    assert(opencloud_workload_manager_start(&manager, "managed-true", 12U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_start(&manager, "managed-true", 13U) == OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE);
    assert(opencloud_workload_manager_delete(&manager, "managed-true") == OPENCLOUD_WORKLOAD_MANAGER_ERROR_STATE);
    for (attempts = 0U; attempts < 100U; ++attempts) {
        assert(opencloud_workload_manager_refresh(&manager, "managed-true", 14U + attempts) == OPENCLOUD_WORKLOAD_MANAGER_OK);
        record = opencloud_workload_manager_find(&manager, "managed-true");
        if (record->state == OPENCLOUD_WORKLOAD_STATE_EXITED) break;
        (void)nanosleep(&delay, NULL);
    }
    assert(record != NULL && record->state == OPENCLOUD_WORKLOAD_STATE_EXITED);
    assert(record->exit_code == 0 && record->finished_at >= record->started_at);
    assert(opencloud_workload_manager_delete(&manager, "managed-true") == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_find(&manager, "managed-true") == NULL);
    assert(opencloud_workload_manager_submit(&manager, &spec, 100U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_delete(&manager, "managed-true") == OPENCLOUD_WORKLOAD_MANAGER_OK);

    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "managed-sleep");
    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/sleep");
    spec.argument_count = 1U;
    (void)snprintf(spec.arguments[0], sizeof(spec.arguments[0]), "10");
    assert(opencloud_workload_manager_submit(&manager, &spec, 200U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_start(&manager, "managed-sleep", 201U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_stop(&manager, "managed-sleep", 202U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    record = opencloud_workload_manager_find(&manager, "managed-sleep");
    assert(record != NULL && record->state == OPENCLOUD_WORKLOAD_STATE_STOPPED);
    assert(record->finished_at == 202U);
    assert(opencloud_workload_manager_delete(&manager, "managed-sleep") == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_find(&manager, "managed-sleep") == NULL);
    assert(opencloud_workload_manager_delete(&manager, "managed-sleep") == OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND);
    assert(opencloud_workload_manager_stop(&manager, "managed-sleep", 203U) == OPENCLOUD_WORKLOAD_MANAGER_ERROR_NOT_FOUND);

    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "managed-output");
    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/printf");
    spec.argument_count = 1U;
    (void)snprintf(spec.arguments[0], sizeof(spec.arguments[0]), "captured-output");
    assert(opencloud_workload_manager_submit(&manager, &spec, 300U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_start(&manager, "managed-output", 301U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    for (attempts = 0U; attempts < 100U; ++attempts) {
        assert(opencloud_workload_manager_refresh(&manager, "managed-output", 302U + attempts) == OPENCLOUD_WORKLOAD_MANAGER_OK);
        record = opencloud_workload_manager_find(&manager, "managed-output");
        if (record->state == OPENCLOUD_WORKLOAD_STATE_EXITED) break;
        (void)nanosleep(&delay, NULL);
    }
    assert(record != NULL && record->state == OPENCLOUD_WORKLOAD_STATE_EXITED);
    assert(record->output_size == strlen("captured-output"));
    assert(memcmp(record->output, "captured-output", record->output_size) == 0);
    assert(record->output_truncated == 0);

    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "managed-truncated");
    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/head");
    spec.argument_count = 3U;
    (void)snprintf(spec.arguments[0], sizeof(spec.arguments[0]), "-c");
    (void)snprintf(spec.arguments[1], sizeof(spec.arguments[1]), "8192");
    (void)snprintf(spec.arguments[2], sizeof(spec.arguments[2]), "/dev/zero");
    assert(opencloud_workload_manager_submit(&manager, &spec, 400U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    assert(opencloud_workload_manager_start(&manager, "managed-truncated", 401U) == OPENCLOUD_WORKLOAD_MANAGER_OK);
    for (attempts = 0U; attempts < 100U; ++attempts) {
        assert(opencloud_workload_manager_refresh(&manager, "managed-truncated", 402U + attempts) == OPENCLOUD_WORKLOAD_MANAGER_OK);
        record = opencloud_workload_manager_find(&manager, "managed-truncated");
        if (record->state == OPENCLOUD_WORKLOAD_STATE_EXITED) break;
        (void)nanosleep(&delay, NULL);
    }
    assert(record != NULL && record->state == OPENCLOUD_WORKLOAD_STATE_EXITED);
    assert(record->output_size == OPENCLOUD_WORKLOAD_OUTPUT_CAPACITY);
    assert(record->output_truncated == 1);

    (void)puts("OpenCloud workload manager tests passed.");
    return 0;
}
