#include "opencloud/node.h"

#include <stddef.h>
#include <string.h>

static int copy_string(char *destination, size_t capacity, const char *source)
{
    size_t length;

    if (destination == NULL || source == NULL || capacity == 0U) {
        return 0;
    }

    length = strlen(source);
    if (length == 0U || length >= capacity) {
        return 0;
    }

    (void)memcpy(destination, source, length + 1U);
    return 1;
}

void opencloud_node_config_init(opencloud_node_config *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    (void)copy_string(config->node_id, sizeof(config->node_id), "local-node");
    (void)copy_string(config->node_name, sizeof(config->node_name), "OpenCloud Node");
    config->heartbeat_interval_seconds = 30U;
}

opencloud_node_result opencloud_node_init(
    opencloud_node *node,
    const opencloud_node_config *config
)
{
    opencloud_node initialized;

    if (node == NULL || config == NULL) {
        return OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT;
    }

    if (config->node_id[0] == '\0' ||
        config->node_name[0] == '\0' ||
        memchr(config->node_id, '\0', sizeof(config->node_id)) == NULL ||
        memchr(config->node_name, '\0', sizeof(config->node_name)) == NULL ||
        config->heartbeat_interval_seconds == 0U ||
        config->heartbeat_interval_seconds > 3600U) {
        return OPENCLOUD_NODE_ERROR_INVALID_CONFIG;
    }

    (void)memset(&initialized, 0, sizeof(initialized));
    initialized.config = *config;
    initialized.capabilities.platform = opencloud_get_platform_info();
    initialized.capabilities.logical_cpu_count =
        initialized.capabilities.platform.logical_cpu_count;
    initialized.capabilities.memory_bytes = 0U;
    initialized.state = OPENCLOUD_NODE_STATE_INITIALIZED;

    *node = initialized;
    return OPENCLOUD_NODE_OK;
}

opencloud_node_result opencloud_node_start(opencloud_node *node)
{
    if (node == NULL) {
        return OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT;
    }
    if (node->state != OPENCLOUD_NODE_STATE_INITIALIZED &&
        node->state != OPENCLOUD_NODE_STATE_STOPPED) {
        return OPENCLOUD_NODE_ERROR_INVALID_STATE;
    }

    node->state = OPENCLOUD_NODE_STATE_RUNNING;
    return OPENCLOUD_NODE_OK;
}

opencloud_node_result opencloud_node_stop(opencloud_node *node)
{
    if (node == NULL) {
        return OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT;
    }
    if (node->state != OPENCLOUD_NODE_STATE_RUNNING) {
        return OPENCLOUD_NODE_ERROR_INVALID_STATE;
    }

    node->state = OPENCLOUD_NODE_STATE_STOPPED;
    return OPENCLOUD_NODE_OK;
}

const char *opencloud_node_state_name(opencloud_node_state state)
{
    switch (state) {
    case OPENCLOUD_NODE_STATE_UNINITIALIZED: return "uninitialized";
    case OPENCLOUD_NODE_STATE_INITIALIZED: return "initialized";
    case OPENCLOUD_NODE_STATE_RUNNING: return "running";
    case OPENCLOUD_NODE_STATE_STOPPED: return "stopped";
    default: return "unknown";
    }
}

const char *opencloud_node_result_name(opencloud_node_result result)
{
    switch (result) {
    case OPENCLOUD_NODE_OK: return "ok";
    case OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT: return "invalid argument";
    case OPENCLOUD_NODE_ERROR_INVALID_CONFIG: return "invalid configuration";
    case OPENCLOUD_NODE_ERROR_INVALID_STATE: return "invalid lifecycle state";
    default: return "unknown error";
    }
}
