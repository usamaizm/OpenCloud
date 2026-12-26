#include "opencloud/workload.h"

#include <ctype.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

void opencloud_workload_spec_init(opencloud_workload_spec *spec)
{
    if (spec == NULL) return;
    (void)memset(spec, 0, sizeof(*spec));
    spec->version = OPENCLOUD_WORKLOAD_SPEC_VERSION;
}

static int terminated(const char *value, size_t capacity)
{
    return memchr(value, '\0', capacity) != NULL;
}

#ifdef _WIN32
static int absolute_path(const char *path)
{
    return (isalpha((unsigned char)path[0]) && path[1] == ':' &&
            (path[2] == '\\' || path[2] == '/')) ||
           (path[0] == '\\' && path[1] == '\\');
}
#else
static int absolute_path(const char *path)
{
    return path[0] == '/';
}
#endif

opencloud_workload_result opencloud_workload_validate(const opencloud_workload_spec *spec)
{
    uint32_t i;
    if (spec == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (spec->version != OPENCLOUD_WORKLOAD_SPEC_VERSION)
        return OPENCLOUD_WORKLOAD_ERROR_VERSION;
    if (!terminated(spec->workload_id, sizeof(spec->workload_id)) ||
        !terminated(spec->executable, sizeof(spec->executable)) ||
        !terminated(spec->working_directory, sizeof(spec->working_directory)) ||
        spec->workload_id[0] == '\0' || !absolute_path(spec->executable) ||
        spec->argument_count > OPENCLOUD_WORKLOAD_MAX_ARGS)
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
    for (i = 0U; i < spec->argument_count; ++i) {
        if (!terminated(spec->arguments[i], sizeof(spec->arguments[i])) ||
            spec->arguments[i][0] == '\0')
            return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
    }
    if (spec->working_directory[0] != '\0' && !absolute_path(spec->working_directory))
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
#ifndef _WIN32
    if (spec->memory_limit_bytes > (uint64_t)SIZE_MAX)
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
#else
    if (spec->memory_limit_bytes > (uint64_t)((SIZE_T)-1))
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
#endif
    return OPENCLOUD_WORKLOAD_OK;
}

const char *opencloud_workload_result_name(opencloud_workload_result result)
{
    switch (result) {
    case OPENCLOUD_WORKLOAD_OK: return "ok";
    case OPENCLOUD_WORKLOAD_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_WORKLOAD_ERROR_VERSION: return "unsupported workload spec version";
    case OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC: return "invalid workload specification";
    case OPENCLOUD_WORKLOAD_ERROR_UNSUPPORTED: return "backend unsupported on this platform";
    case OPENCLOUD_WORKLOAD_ERROR_SYSTEM: return "operating system error";
    default: return "unknown workload error";
    }
}
