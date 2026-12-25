#include "opencloud/config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int valid_config(const opencloud_node_config *config)
{
    size_t i;
    if (config == NULL ||
        memchr(config->node_id, '\0', sizeof(config->node_id)) == NULL ||
        memchr(config->node_name, '\0', sizeof(config->node_name)) == NULL ||
        config->node_id[0] == '\0' || config->node_name[0] == '\0' ||
        config->heartbeat_interval_seconds == 0U ||
        config->heartbeat_interval_seconds > 3600U) return 0;
    for (i = 0U; config->node_id[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)config->node_id[i];
        if (!(isalnum(c) || c == '-' || c == '_' || c == '.')) return 0;
    }
    for (i = 0U; config->node_name[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)config->node_name[i];
        if (c < 32U || c == 127U || c == '=' || c == '#') return 0;
    }
    return 1;
}

static void trim(char *value)
{
    size_t length;
    char *start = value;
    while (*start != '\0' && isspace((unsigned char)*start)) ++start;
    if (start != value) memmove(value, start, strlen(start) + 1U);
    length = strlen(value);
    while (length > 0U && isspace((unsigned char)value[length - 1U])) {
        value[--length] = '\0';
    }
}

opencloud_config_result opencloud_config_load(
    const char *path,
    opencloud_node_config *config
)
{
    FILE *file;
    char line[512];
    unsigned int seen = 0U;
    opencloud_node_config loaded;
    if (path == NULL || config == NULL || path[0] == '\0')
        return OPENCLOUD_CONFIG_ERROR_ARGUMENT;
    file = fopen(path, "r");
    if (file == NULL) return OPENCLOUD_CONFIG_ERROR_IO;

    opencloud_node_config_init(&loaded);
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *separator;
        char *key;
        char *value;
        if (strchr(line, '\n') == NULL && !feof(file)) {
            (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
        }
        trim(line);
        if (line[0] == '\0' || line[0] == '#') continue;
        separator = strchr(line, '=');
        if (separator == NULL) {
            (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
        }
        *separator = '\0';
        key = line;
        value = separator + 1;
        trim(key);
        trim(value);
        if (strcmp(key, "node_id") == 0) {
            if ((seen & 1U) != 0U || strlen(value) >= sizeof(loaded.node_id)) {
                (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
            }
            (void)strcpy(loaded.node_id, value); seen |= 1U;
        } else if (strcmp(key, "node_name") == 0) {
            if ((seen & 2U) != 0U || strlen(value) >= sizeof(loaded.node_name)) {
                (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
            }
            (void)strcpy(loaded.node_name, value); seen |= 2U;
        } else if (strcmp(key, "heartbeat_interval_seconds") == 0) {
            char *end = NULL;
            unsigned long parsed;
            if ((seen & 4U) != 0U || value[0] == '-') {
                (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
            }
            parsed = strtoul(value, &end, 10);
            if (end == value || *end != '\0' || parsed > 3600UL) {
                (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
            }
            loaded.heartbeat_interval_seconds = (uint32_t)parsed; seen |= 4U;
        } else {
            (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_FORMAT;
        }
    }
    if (ferror(file) != 0) {
        (void)fclose(file); return OPENCLOUD_CONFIG_ERROR_IO;
    }
    (void)fclose(file);
    if (!valid_config(&loaded)) return OPENCLOUD_CONFIG_ERROR_INVALID;
    *config = loaded;
    return OPENCLOUD_CONFIG_OK;
}

opencloud_config_result opencloud_config_save(
    const char *path,
    const opencloud_node_config *config
)
{
    FILE *file;
    int write_failed;
    int close_failed;
    if (path == NULL || path[0] == '\0' || config == NULL)
        return OPENCLOUD_CONFIG_ERROR_ARGUMENT;
    if (!valid_config(config)) return OPENCLOUD_CONFIG_ERROR_INVALID;
    file = fopen(path, "w");
    if (file == NULL) return OPENCLOUD_CONFIG_ERROR_IO;
    write_failed = fprintf(file,
        "node_id=%s\nnode_name=%s\nheartbeat_interval_seconds=%u\n",
        config->node_id, config->node_name,
        (unsigned int)config->heartbeat_interval_seconds) < 0;
    if (fflush(file) != 0) write_failed = 1;
    close_failed = fclose(file) != 0;
    return (write_failed || close_failed) ?
        OPENCLOUD_CONFIG_ERROR_IO : OPENCLOUD_CONFIG_OK;
}

const char *opencloud_config_result_name(opencloud_config_result result)
{
    switch (result) {
    case OPENCLOUD_CONFIG_OK: return "ok";
    case OPENCLOUD_CONFIG_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_CONFIG_ERROR_IO: return "I/O error";
    case OPENCLOUD_CONFIG_ERROR_FORMAT: return "invalid configuration file format";
    case OPENCLOUD_CONFIG_ERROR_INVALID: return "invalid configuration values";
    default: return "unknown error";
    }
}
