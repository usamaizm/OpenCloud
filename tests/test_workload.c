#define _POSIX_C_SOURCE 200809L
#include "opencloud/workload.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int main(void)
{
    opencloud_workload_spec spec;
    opencloud_workload_process process = {0, 0, -1, -1, -1};
    opencloud_workload_result result;
    int running = 1;
    int exit_code = -1;
    struct timespec delay = {0, 10000000L};

    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "test-true");
    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/true");
    assert(opencloud_workload_validate(&spec) == OPENCLOUD_WORKLOAD_OK);
    spec.version = 99U;
    assert(opencloud_workload_validate(&spec) == OPENCLOUD_WORKLOAD_ERROR_VERSION);
    spec.version = OPENCLOUD_WORKLOAD_SPEC_VERSION;
    (void)snprintf(spec.executable, sizeof(spec.executable), "true");
    assert(opencloud_workload_validate(&spec) == OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC);
    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/true");
    result = opencloud_workload_start(&spec, &process);
    assert(result == OPENCLOUD_WORKLOAD_OK);
    do {
        assert(opencloud_workload_poll(&process, &running, &exit_code) == OPENCLOUD_WORKLOAD_OK);
        if (running) (void)nanosleep(&delay, NULL);
    } while (running);
    assert(exit_code == 0);
    assert(process.active == 0);
    {
        char output[8];
        size_t received = 0U;
        assert(opencloud_workload_read_output(&process, output, sizeof(output), &received) == OPENCLOUD_WORKLOAD_OK);
    }

    (void)snprintf(spec.executable, sizeof(spec.executable), "/usr/bin/sleep");
    spec.argument_count = 1U;
    (void)snprintf(spec.arguments[0], sizeof(spec.arguments[0]), "10");
    assert(opencloud_workload_start(&spec, &process) == OPENCLOUD_WORKLOAD_OK);
    assert(opencloud_workload_stop(&process) == OPENCLOUD_WORKLOAD_OK);
    assert(process.active == 0);
    {
        char output[8];
        size_t received = 0U;
        assert(opencloud_workload_read_output(&process, output, sizeof(output), &received) == OPENCLOUD_WORKLOAD_OK);
    }
    (void)puts("OpenCloud workload tests passed.");
    return 0;
}
