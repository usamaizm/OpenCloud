#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "opencloud/node.h"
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

static void test_node_defaults_and_lifecycle(void)
{
    opencloud_node_config config;
    opencloud_node node;

    opencloud_node_config_init(&config);
    assert(strcmp(config.node_id, "local-node") == 0);
    assert(config.heartbeat_interval_seconds == 30U);

    assert(opencloud_node_init(&node, &config) == OPENCLOUD_NODE_OK);
    assert(node.state == OPENCLOUD_NODE_STATE_INITIALIZED);
    assert(node.capabilities.platform.operating_system != NULL);
    assert(node.capabilities.logical_cpu_count ==
           node.capabilities.platform.logical_cpu_count);

    assert(opencloud_node_start(&node) == OPENCLOUD_NODE_OK);
    assert(node.state == OPENCLOUD_NODE_STATE_RUNNING);
    assert(opencloud_node_start(&node) == OPENCLOUD_NODE_ERROR_INVALID_STATE);

    assert(opencloud_node_stop(&node) == OPENCLOUD_NODE_OK);
    assert(node.state == OPENCLOUD_NODE_STATE_STOPPED);
    assert(opencloud_node_stop(&node) == OPENCLOUD_NODE_ERROR_INVALID_STATE);

    assert(opencloud_node_start(&node) == OPENCLOUD_NODE_OK);
    assert(opencloud_node_stop(&node) == OPENCLOUD_NODE_OK);
}

static void test_node_rejects_invalid_configuration(void)
{
    opencloud_node_config config;
    opencloud_node node;

    opencloud_node_config_init(&config);
    config.node_id[0] = '\0';
    assert(opencloud_node_init(&node, &config) ==
           OPENCLOUD_NODE_ERROR_INVALID_CONFIG);

    opencloud_node_config_init(&config);
    config.heartbeat_interval_seconds = 0U;
    assert(opencloud_node_init(&node, &config) ==
           OPENCLOUD_NODE_ERROR_INVALID_CONFIG);

    assert(opencloud_node_init(NULL, &config) ==
           OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT);
    assert(opencloud_node_start(NULL) ==
           OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT);
    assert(opencloud_node_stop(NULL) ==
           OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT);
}

int main(void)
{
    test_version();
    test_platform_info();
    test_node_defaults_and_lifecycle();
    test_node_rejects_invalid_configuration();
    (void)puts("OpenCloud core tests passed.");
    return 0;
}
