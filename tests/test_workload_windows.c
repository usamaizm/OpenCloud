#define WIN32_LEAN_AND_MEAN
#include "opencloud/workload.h"

#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    opencloud_workload_spec spec;
    opencloud_workload_process process = {0, 0, -1, -1, -1};
    char system_directory[MAX_PATH + 1U];
    char ping_path[MAX_PATH + 1U];
    char output[1024];
    size_t received = 0U;
    size_t total_received = 0U;
    DWORD directory_length;
    int running = 1;
    int exit_code = -1;
    unsigned int attempts;

    directory_length = GetSystemDirectoryA(system_directory, MAX_PATH);
    assert(directory_length != 0U && directory_length < MAX_PATH);
    assert(strlen(system_directory) + sizeof("\\whoami.exe") < sizeof(system_directory));
    (void)strcat(system_directory, "\\whoami.exe");

    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "windows-whoami");
    (void)snprintf(spec.executable, sizeof(spec.executable), "%s", system_directory);
    spec.cpu_time_limit_seconds = 5U;
    spec.memory_limit_bytes = 256U * 1024U * 1024U;
    assert(opencloud_workload_validate(&spec) == OPENCLOUD_WORKLOAD_OK);
    assert(opencloud_workload_start(&spec, &process) == OPENCLOUD_WORKLOAD_OK);
    for (attempts = 0U; attempts < 500U && running; ++attempts) {
        assert(opencloud_workload_read_output(&process, output, sizeof(output), &received) == OPENCLOUD_WORKLOAD_OK);
        total_received += received;
        assert(opencloud_workload_poll(&process, &running, &exit_code) == OPENCLOUD_WORKLOAD_OK);
        if (running) Sleep(10U);
    }
    assert(running == 0);
    assert(exit_code == 0);
    assert(opencloud_workload_read_output(&process, output, sizeof(output), &received) == OPENCLOUD_WORKLOAD_OK);
    total_received += received;
    assert(total_received != 0U);

    directory_length = GetSystemDirectoryA(ping_path, MAX_PATH);
    assert(directory_length != 0U && directory_length < MAX_PATH);
    assert(strlen(ping_path) + sizeof("\\ping.exe") < sizeof(ping_path));
    (void)strcat(ping_path, "\\ping.exe");
    opencloud_workload_spec_init(&spec);
    (void)snprintf(spec.workload_id, sizeof(spec.workload_id), "windows-ping-stop");
    (void)snprintf(spec.executable, sizeof(spec.executable), "%s", ping_path);
    spec.argument_count = 3U;
    (void)snprintf(spec.arguments[0], sizeof(spec.arguments[0]), "-n");
    (void)snprintf(spec.arguments[1], sizeof(spec.arguments[1]), "30");
    (void)snprintf(spec.arguments[2], sizeof(spec.arguments[2]), "127.0.0.1");
    assert(opencloud_workload_start(&spec, &process) == OPENCLOUD_WORKLOAD_OK);
    Sleep(50U);
    assert(opencloud_workload_stop(&process) == OPENCLOUD_WORKLOAD_OK);
    assert(process.active == 0);
    (void)puts("OpenCloud Windows workload tests passed.");
    return 0;
}
