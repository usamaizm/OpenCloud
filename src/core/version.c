#include "opencloud/version.h"

#define OPENCLOUD_STRINGIFY_IMPL(value) #value
#define OPENCLOUD_STRINGIFY(value) OPENCLOUD_STRINGIFY_IMPL(value)

const char *opencloud_version(void)
{
    return OPENCLOUD_STRINGIFY(OPENCLOUD_VERSION_MAJOR) "."
           OPENCLOUD_STRINGIFY(OPENCLOUD_VERSION_MINOR) "."
           OPENCLOUD_STRINGIFY(OPENCLOUD_VERSION_PATCH);
}
