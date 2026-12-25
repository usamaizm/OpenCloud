#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "opencloud/platform.h"
#include "opencloud/version.h"

static void test_version(void)
{
    const char *version = opencloud_version();

    assert(version != NULL);
    assert(strcmp(version, "0.1.0") == 0);
}

static void test_platform_info(void)
{
    const opencloud_platform_info info = opencloud_get_platform_info();

    assert(info.operating_system != NULL);
    assert(info.architecture != NULL);
    assert(info.compiler != NULL);
    assert(info.operating_system[0] != '\0');
    assert(info.architecture[0] != '\0');
    assert(info.compiler[0] != '\0');
}

int main(void)
{
    test_version();
    test_platform_info();
    (void)puts("OpenCloud core tests passed.");
    return 0;
}
