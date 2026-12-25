#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "opencloud/agent.h"
#include "opencloud/config.h"
#include "opencloud/identity.h"
#include "opencloud/node.h"
#include "opencloud/version.h"

static volatile sig_atomic_t keep_running = 1;

static void handle_signal(int signal_number)
{
    (void)signal_number;
    keep_running = 0;
}

static int should_continue(void *context)
{
    (void)context;
    return keep_running != 0;
}

static void print_heartbeat(const opencloud_node *node, void *context)
{
    (void)context;
    (void)printf("heartbeat node=%s state=%s cpus=%u memory_bytes=%llu\n",
                 node->config.node_id,
                 opencloud_node_state_name(node->state),
                 (unsigned int)node->capabilities.logical_cpu_count,
                 (unsigned long long)node->capabilities.memory_bytes);
    (void)fflush(stdout);
}

static int load_config_or_defaults(const char *path, opencloud_node_config *config)
{
    opencloud_config_result result;
    opencloud_node_config_init(config);
    result = opencloud_config_load(path, config);
    if (result == OPENCLOUD_CONFIG_OK) return 0;
    if (result == OPENCLOUD_CONFIG_ERROR_IO) {
        (void)fprintf(stderr, "Cannot read config '%s': %s\n", path,
                      opencloud_config_result_name(result));
    } else {
        (void)fprintf(stderr, "Invalid config '%s': %s\n", path,
                      opencloud_config_result_name(result));
    }
    return 1;
}

static int print_node_info(const char *config_path)
{
    opencloud_node_config config;
    opencloud_node node;
    opencloud_node_result result;
    if (config_path != NULL) {
        if (load_config_or_defaults(config_path, &config) != 0) return 1;
    } else {
        opencloud_node_config_init(&config);
    }

    result = opencloud_node_init(&node, &config);
    if (result != OPENCLOUD_NODE_OK) {
        (void)fprintf(stderr, "Unable to initialize node: %s\n",
                      opencloud_node_result_name(result));
        return 1;
    }

    (void)printf("OpenCloud local node\n");
    (void)printf("Version:       %s\n", opencloud_version());
    (void)printf("Node ID:       %s\n", node.config.node_id);
    (void)printf("Node name:     %s\n", node.config.node_name);
    (void)printf("State:         %s\n", opencloud_node_state_name(node.state));
    (void)printf("OS:            %s\n", node.capabilities.platform.operating_system);
    (void)printf("Architecture:  %s\n", node.capabilities.platform.architecture);
    (void)printf("Compiler:      %s\n", node.capabilities.platform.compiler);
    if (node.capabilities.logical_cpu_count > 0U) {
        (void)printf("Logical CPUs:  %u\n",
                      (unsigned int)node.capabilities.logical_cpu_count);
    } else {
        (void)printf("Logical CPUs:  unknown\n");
    }
    if (node.capabilities.memory_bytes > 0U) {
        (void)printf("Memory:        %llu bytes\n",
                      (unsigned long long)node.capabilities.memory_bytes);
    } else {
        (void)printf("Memory:        unknown\n");
    }
    (void)printf("Heartbeat:     %u seconds\n",
                  (unsigned int)node.config.heartbeat_interval_seconds);
    return 0;
}

static int initialize_config(const char *path, const char *id, const char *name)
{
    opencloud_node_config config;
    opencloud_config_result result;
    opencloud_node_config_init(&config);
    if (id != NULL) {
        const size_t length = strlen(id);
        if (length == 0U || length >= sizeof(config.node_id)) return 2;
        (void)memcpy(config.node_id, id, length + 1U);
    }
    if (name != NULL) {
        const size_t length = strlen(name);
        if (length == 0U || length >= sizeof(config.node_name)) return 2;
        (void)memcpy(config.node_name, name, length + 1U);
    }
    result = opencloud_config_save(path, &config);
    if (result != OPENCLOUD_CONFIG_OK) {
        (void)fprintf(stderr, "Cannot save config: %s\n",
                      opencloud_config_result_name(result));
        return 1;
    }
    (void)printf("Wrote node configuration to %s\n", path);
    (void)printf("Node ID is an operator label, not a cryptographic identity.\n");
    return 0;
}

static int run_agent(const char *config_path)
{
    opencloud_node_config config;
    opencloud_node node;
    opencloud_node_result result;
    int agent_result;

    if (load_config_or_defaults(config_path, &config) != 0) return 1;
    result = opencloud_node_init(&node, &config);
    if (result != OPENCLOUD_NODE_OK) {
        (void)fprintf(stderr, "Node initialization failed: %s\n",
                      opencloud_node_result_name(result));
        return 1;
    }

    keep_running = 1;
    (void)signal(SIGINT, handle_signal);
#ifdef SIGTERM
    (void)signal(SIGTERM, handle_signal);
#endif
    (void)printf("OpenCloud agent starting for node '%s'. Press Ctrl+C to stop.\n",
                 node.config.node_id);
    (void)fflush(stdout);
    agent_result = opencloud_agent_run(&node, should_continue, print_heartbeat, NULL);
    (void)printf("OpenCloud agent stopped (state=%s).\n",
                 opencloud_node_state_name(node.state));
    return agent_result;
}

static void print_usage(const char *program)
{
    (void)printf("OpenCloud %s\n", opencloud_version());
    (void)printf("Usage:\n");
    (void)printf("  %s --help | --version\n", program);
    (void)printf("  %s status [--config FILE]\n", program);
    (void)printf("  %s node info [--config FILE]\n", program);
    (void)printf("  %s node init --config FILE [--id ID] [--name NAME]\n", program);
    (void)printf("  %s agent run [--config FILE]\n", program);
    (void)printf("  %s identity init --dir DIR --id NODE_ID\n", program);
    (void)printf("  %s identity fingerprint --dir DIR\n", program);
}

static const char *option_value(int argc, char **argv, const char *option)
{
    int i;
    for (i = 0; i + 1 < argc; ++i) {
        if (strcmp(argv[i], option) == 0) return argv[i + 1];
    }
    return NULL;
}

int main(int argc, char **argv)
{
    const char *config_path;
    if (argc == 1 || (argc == 2 &&
        (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0))) {
        print_usage(argv[0]); return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        (void)printf("OpenCloud %s\n", opencloud_version()); return 0;
    }

    if (argc >= 3 && strcmp(argv[1], "identity") == 0) {
        const char *directory = option_value(argc, argv, "--dir");
        if (directory == NULL) {
            (void)fprintf(stderr, "identity command requires --dir DIR\n");
            return 2;
        }
        if (strcmp(argv[2], "init") == 0) {
            const char *id = option_value(argc, argv, "--id");
            opencloud_identity_result identity_result;
            if (id == NULL) {
                (void)fprintf(stderr, "identity init requires --id NODE_ID\n");
                return 2;
            }
            identity_result = opencloud_identity_create(directory, id);
            if (identity_result != OPENCLOUD_IDENTITY_OK) {
                (void)fprintf(stderr, "Identity creation failed: %s\n",
                              opencloud_identity_result_name(identity_result));
                return 1;
            }
            (void)printf("Created Ed25519 node identity in %s\n", directory);
            (void)printf("Protect node-key.pem; share only node-cert.pem.\n");
            return 0;
        }
        if (strcmp(argv[2], "fingerprint") == 0) {
            char fingerprint[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
            opencloud_identity_result identity_result =
                opencloud_identity_fingerprint(directory, fingerprint, sizeof(fingerprint));
            if (identity_result != OPENCLOUD_IDENTITY_OK) {
                (void)fprintf(stderr, "Identity check failed: %s\n",
                              opencloud_identity_result_name(identity_result));
                return 1;
            }
            (void)printf("SHA-256 certificate fingerprint: %s\n", fingerprint);
            return 0;
        }
        (void)fprintf(stderr, "Unknown identity command.\n");
        return 2;
    }

    config_path = option_value(argc, argv, "--config");
    if (strcmp(argv[1], "status") == 0) return print_node_info(config_path);
    if (argc >= 3 && strcmp(argv[1], "node") == 0 &&
        strcmp(argv[2], "info") == 0) return print_node_info(config_path);
    if (argc >= 4 && strcmp(argv[1], "node") == 0 &&
        strcmp(argv[2], "init") == 0) {
        const char *id = option_value(argc, argv, "--id");
        const char *name = option_value(argc, argv, "--name");
        if (config_path == NULL) {
            (void)fprintf(stderr, "node init requires --config FILE\n"); return 2;
        }
        return initialize_config(config_path, id, name);
    }
    if (argc >= 3 && strcmp(argv[1], "agent") == 0 &&
        strcmp(argv[2], "run") == 0) {
        if (config_path == NULL) {
            (void)fprintf(stderr, "agent run requires --config FILE\n"); return 2;
        }
        return run_agent(config_path);
    }
    (void)fprintf(stderr, "Unknown command or arguments. Use --help.\n");
    return 2;
}
