#include <stdio.h>
#include <string.h>

#include "opencloud/node.h"
#include "opencloud/platform.h"
#include "opencloud/version.h"

static void print_usage(const char *program)
{
    (void)printf("OpenCloud %s\n", opencloud_version());
    (void)printf("Usage: %s [--help] [--version] [status | node info [--id ID]]\n", program);
    (void)printf("\n");
    (void)printf("Commands:\n");
    (void)printf("  status              Show local node information\n");
    (void)printf("  node info [--id ID] Show configured node identity and capabilities\n");
    (void)printf("\n");
    (void)printf("Options:\n");
    (void)printf("  --help              Show this help message\n");
    (void)printf("  --version           Show version information\n");
}

static int print_node_info(const char *node_id)
{
    opencloud_node_config config;
    opencloud_node node;
    opencloud_node_result result;

    opencloud_node_config_init(&config);
    if (node_id != NULL) {
        const size_t length = strlen(node_id);
        if (length == 0U || length >= sizeof(config.node_id)) {
            (void)fprintf(stderr, "Node ID must contain 1 to %u characters.\n",
                          (unsigned int)(sizeof(config.node_id) - 1U));
            return 2;
        }
        (void)memcpy(config.node_id, node_id, length + 1U);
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
    (void)printf("Memory:        not reported yet\n");
    (void)printf("Heartbeat:     %u seconds (configuration only)\n",
                  (unsigned int)node.config.heartbeat_interval_seconds);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc == 2 && (strcmp(argv[1], "--help") == 0 ||
                      strcmp(argv[1], "-h") == 0)) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        (void)printf("OpenCloud %s\n", opencloud_version());
        return 0;
    }

    if (argc == 2 && strcmp(argv[1], "status") == 0) {
        return print_node_info(NULL);
    }

    if (argc == 3 && strcmp(argv[1], "node") == 0 &&
        strcmp(argv[2], "info") == 0) {
        return print_node_info(NULL);
    }

    if (argc == 5 && strcmp(argv[1], "node") == 0 &&
        strcmp(argv[2], "info") == 0 && strcmp(argv[3], "--id") == 0) {
        return print_node_info(argv[4]);
    }

    (void)fprintf(stderr, "Unknown command or arguments. Use --help.\n");
    return 2;
}
