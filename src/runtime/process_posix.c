#define _POSIX_C_SOURCE 200809L
#include "opencloud/workload.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int child_limit(int resource, rlim_t value)
{
    struct rlimit limit;
    limit.rlim_cur = value;
    limit.rlim_max = value;
    return setrlimit(resource, &limit);
}

opencloud_workload_result opencloud_workload_start(
    const opencloud_workload_spec *spec, opencloud_workload_process *process)
{
    pid_t child;
    char *argv[OPENCLOUD_WORKLOAD_MAX_ARGS + 2U];
    char *environment[] = {"PATH=/usr/bin:/bin", "LANG=C", NULL};
    uint32_t i;
    if (process == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (opencloud_workload_validate(spec) != OPENCLOUD_WORKLOAD_OK)
        return opencloud_workload_validate(spec);
    if (process->active != 0) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    argv[0] = (char *)spec->executable;
    for (i = 0U; i < spec->argument_count; ++i)
        argv[i + 1U] = (char *)spec->arguments[i];
    argv[spec->argument_count + 1U] = NULL;

    child = fork();
    if (child < 0) return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    if (child == 0) {
        struct rlimit core_limit = {0U, 0U};
        if (setrlimit(RLIMIT_CORE, &core_limit) != 0) _exit(126);
        if (spec->cpu_time_limit_seconds > 0U &&
            child_limit(RLIMIT_CPU, (rlim_t)spec->cpu_time_limit_seconds) != 0)
            _exit(126);
#ifdef RLIMIT_AS
        if (spec->memory_limit_bytes > 0U &&
            child_limit(RLIMIT_AS, (rlim_t)spec->memory_limit_bytes) != 0)
            _exit(126);
#else
        if (spec->memory_limit_bytes > 0U) _exit(126);
#endif
        if (spec->working_directory[0] != '\0' &&
            chdir(spec->working_directory) != 0) _exit(126);
        execve(spec->executable, argv, environment);
        _exit(errno == ENOENT ? 127 : 126);
    }
    process->native_id = (int64_t)child;
    process->active = 1;
    return OPENCLOUD_WORKLOAD_OK;
}

opencloud_workload_result opencloud_workload_poll(
    opencloud_workload_process *process, int *running, int *exit_code)
{
    int status;
    pid_t result;
    if (process == NULL || running == NULL || exit_code == NULL)
        return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (process->active == 0) {
        *running = 0;
        return OPENCLOUD_WORKLOAD_OK;
    }
    do { result = waitpid((pid_t)process->native_id, &status, WNOHANG); }
    while (result < 0 && errno == EINTR);
    if (result == 0) { *running = 1; return OPENCLOUD_WORKLOAD_OK; }
    if (result < 0) return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    process->active = 0;
    *running = 0;
    *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) :
        (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 255);
    return OPENCLOUD_WORKLOAD_OK;
}

opencloud_workload_result opencloud_workload_stop(opencloud_workload_process *process)
{
    unsigned int attempt;
    int running = 0;
    int exit_code = 0;
    if (process == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (process->active == 0) return OPENCLOUD_WORKLOAD_OK;
    if (kill((pid_t)process->native_id, SIGTERM) != 0 && errno != ESRCH)
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    for (attempt = 0U; attempt < 20U; ++attempt) {
        struct timespec delay = {0, 50000000L};
        if (opencloud_workload_poll(process, &running, &exit_code) != OPENCLOUD_WORKLOAD_OK)
            return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
        if (running == 0) return OPENCLOUD_WORKLOAD_OK;
        (void)nanosleep(&delay, NULL);
    }
    if (kill((pid_t)process->native_id, SIGKILL) != 0 && errno != ESRCH)
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    while (waitpid((pid_t)process->native_id, NULL, 0) < 0) {
        if (errno == EINTR) continue;
        if (errno == ECHILD) break;
        return OPENCLOUD_WORKLOAD_ERROR_SYSTEM;
    }
    process->active = 0;
    return OPENCLOUD_WORKLOAD_OK;
}
