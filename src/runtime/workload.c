#include "opencloud/workload.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <ctype.h>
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

opencloud_workload_result opencloud_workload_validate(const opencloud_workload_spec *spec)
{
    uint32_t i;
    if (spec == NULL) return OPENCLOUD_WORKLOAD_ERROR_ARGUMENT;
    if (spec->version != OPENCLOUD_WORKLOAD_SPEC_VERSION)
        return OPENCLOUD_WORKLOAD_ERROR_VERSION;
    if (!terminated(spec->workload_id, sizeof(spec->workload_id)) ||
        !terminated(spec->executable, sizeof(spec->executable)) ||
        !terminated(spec->working_directory, sizeof(spec->working_directory)) ||
        spec->workload_id[0] == '\0' ||
#ifdef _WIN32
        !((isalpha((unsigned char)spec->executable[0]) && spec->executable[1] == ':' && (spec->executable[2] == '\\\\' || spec->executable[2] == '/')) || (spec->executable[0] == '\\\\' && spec->executable[1] == '\\\\')) ||
#else
        spec->executable[0] != '/' ||
#endif
        spec->argument_count > OPENCLOUD_WORKLOAD_MAX_ARGS)
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
    for (i = 0U; i < spec->argument_count; ++i) {
        if (!terminated(spec->arguments[i], sizeof(spec->arguments[i])) ||
            spec->arguments[i][0] == '\0')
            return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
    }
    if (spec->working_directory[0] != '\0') {
#ifdef _WIN32
        if (!((isalpha((unsigned char)spec->working_directory[0]) && spec->working_directory[1] == ':' && (spec->working_directory[2] == '\\\\' || spec->working_directory[2] == '/')) || (spec->working_directory[0] == '\\\\' && spec->working_directory[1] == '\\\\')))
            return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
#else
        if (spec->working_directory[0] != '/') return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
#endif
    }
    if (spec->memory_limit_bytes > (uint64_t)SIZE_MAX)
        return OPENCLOUD_WORKLOAD_ERROR_INVALID_SPEC;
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
