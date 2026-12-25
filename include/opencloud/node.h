#ifndef OPENCLOUD_NODE_H
#define OPENCLOUD_NODE_H

#include <stdint.h>

#include "opencloud/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPENCLOUD_NODE_ID_MAX 64
#define OPENCLOUD_NODE_NAME_MAX 128

typedef enum opencloud_node_state {
    OPENCLOUD_NODE_STATE_UNINITIALIZED = 0,
    OPENCLOUD_NODE_STATE_INITIALIZED,
    OPENCLOUD_NODE_STATE_RUNNING,
    OPENCLOUD_NODE_STATE_STOPPED
} opencloud_node_state;

typedef enum opencloud_node_result {
    OPENCLOUD_NODE_OK = 0,
    OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT,
    OPENCLOUD_NODE_ERROR_INVALID_CONFIG,
    OPENCLOUD_NODE_ERROR_INVALID_STATE
} opencloud_node_result;

typedef struct opencloud_node_config {
    char node_id[OPENCLOUD_NODE_ID_MAX];
    char node_name[OPENCLOUD_NODE_NAME_MAX];
    uint32_t heartbeat_interval_seconds;
} opencloud_node_config;

typedef struct opencloud_node_capabilities {
    opencloud_platform_info platform;
    uint32_t logical_cpu_count;
    uint64_t memory_bytes; /* Zero means not currently reported. */
} opencloud_node_capabilities;

typedef struct opencloud_node {
    opencloud_node_config config;
    opencloud_node_capabilities capabilities;
    opencloud_node_state state;
} opencloud_node;

/* Fill a configuration with safe local-development defaults. */
void opencloud_node_config_init(opencloud_node_config *config);

/* Validate and initialize a node. No resources or privileges are acquired. */
opencloud_node_result opencloud_node_init(
    opencloud_node *node,
    const opencloud_node_config *config
);

/* Lifecycle transitions are explicit and safe to call only in valid states. */
opencloud_node_result opencloud_node_start(opencloud_node *node);
opencloud_node_result opencloud_node_stop(opencloud_node *node);

const char *opencloud_node_state_name(opencloud_node_state state);
const char *opencloud_node_result_name(opencloud_node_result result);

#ifdef __cplusplus
}
#endif

#endif
