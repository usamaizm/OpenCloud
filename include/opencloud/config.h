#ifndef OPENCLOUD_CONFIG_H
#define OPENCLOUD_CONFIG_H

#include "opencloud/node.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum opencloud_config_result {
    OPENCLOUD_CONFIG_OK = 0,
    OPENCLOUD_CONFIG_ERROR_ARGUMENT,
    OPENCLOUD_CONFIG_ERROR_IO,
    OPENCLOUD_CONFIG_ERROR_FORMAT,
    OPENCLOUD_CONFIG_ERROR_INVALID
} opencloud_config_result;

/* Read/write a strict UTF-8-compatible key=value configuration file.
 * The file contains non-secret settings only. Protect it with OS permissions.
 */
opencloud_config_result opencloud_config_load(
    const char *path,
    opencloud_node_config *config
);
opencloud_config_result opencloud_config_save(
    const char *path,
    const opencloud_node_config *config
);
const char *opencloud_config_result_name(opencloud_config_result result);

#ifdef __cplusplus
}
#endif

#endif
