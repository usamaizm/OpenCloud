#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <signal.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <openssl/applink.c>
#include "opencloud/windows_service.h"
#endif

#include "opencloud/agent.h"
#include "opencloud/cluster.h"
#include "opencloud/cluster_service.h"
#include "opencloud/config.h"
#include "opencloud/identity.h"
#include "opencloud/node.h"
#include "opencloud/version.h"
#include "opencloud/workload_service.h"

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
    (void)printf("  %s cluster approve --trust FILE --id ID --fingerprint SHA256\n", program);
    (void)printf("  %s cluster list --trust FILE\n", program);
    (void)printf("  %s cluster role --trust FILE --id ID --role worker|observer|operator\n", program);
    (void)printf("  %s cluster serve --trust FILE --trust-bundle PEM --inventory FILE --identity-dir DIR --port PORT [--bind HOST] [--timeout SEC]\n", program);
    (void)printf("  %s cluster join --identity-dir DIR --id ID --host HOST --port PORT --coordinator-cert FILE --coordinator-fingerprint SHA256 [--interval SEC]\n", program);
    (void)printf("  %s workload supervisor --socket PATH --state FILE\n", program);
#ifdef _WIN32
    (void)printf("  %s workload service install|uninstall --name NAME [--display-name TEXT] [--socket PIPE] [--state FILE]\n", program);
#endif
    (void)printf("  %s workload submit --socket PATH --id ID --exec ABSOLUTE_PATH [--workdir DIR] [--arg ARG]... [--cpu SEC] [--memory BYTES]\n", program);
    (void)printf("  %s workload start|stop|inspect|logs|delete --socket PATH ID\n", program);
    (void)printf("  %s workload list --socket PATH\n", program);
}

static const char *option_value(int argc, char **argv, const char *option)
{
    int i;
    for (i = 0; i + 1 < argc; ++i) {
        if (strcmp(argv[i], option) == 0) return argv[i + 1];
    }
    return NULL;
}


static int cluster_approve_command(const char *trust_path, const char *node_id,
                                   const char *fingerprint)
{
    opencloud_cluster cluster;
    FILE *existing;
    if (trust_path == NULL || node_id == NULL || fingerprint == NULL) return 2;
    existing = fopen(trust_path, "r");
    if (existing != NULL) {
        (void)fclose(existing);
        if (opencloud_cluster_trust_load(trust_path, &cluster) != OPENCLOUD_CLUSTER_OK) {
            (void)fprintf(stderr, "Trust registry is invalid; refusing to replace it.\n");
            return 1;
        }
    } else if (errno == ENOENT) opencloud_cluster_init(&cluster);
    else {
        (void)fprintf(stderr, "Cannot access trust registry; refusing to initialize a new one.\n");
        return 1;
    }
    if (opencloud_cluster_approve_peer(&cluster, node_id, fingerprint) != OPENCLOUD_CLUSTER_OK) {
        (void)fprintf(stderr, "Peer approval failed. Check node ID, fingerprint, and capacity.\n");
        return 1;
    }
    if (opencloud_cluster_trust_save(trust_path, &cluster) != OPENCLOUD_CLUSTER_OK) {
        (void)fprintf(stderr, "Unable to securely save trust registry.\n");
        return 1;
    }
    (void)printf("Approved peer '%s' (%s).\n", node_id, fingerprint);
    return 0;
}

static const char *cluster_role_label(opencloud_cluster_role role)
{
    switch (role) {
    case OPENCLOUD_CLUSTER_ROLE_WORKER: return "worker";
    case OPENCLOUD_CLUSTER_ROLE_OBSERVER: return "observer";
    case OPENCLOUD_CLUSTER_ROLE_OPERATOR: return "operator";
    default: return "invalid";
    }
}

static int cluster_role_command(const char *trust_path, const char *node_id,
                                const char *role_text)
{
    opencloud_cluster cluster;
    opencloud_cluster_role role;
    if (trust_path == NULL || node_id == NULL || role_text == NULL ||
        opencloud_cluster_trust_load(trust_path, &cluster) != OPENCLOUD_CLUSTER_OK)
        return 2;
    if (strcmp(role_text, "worker") == 0) role = OPENCLOUD_CLUSTER_ROLE_WORKER;
    else if (strcmp(role_text, "observer") == 0) role = OPENCLOUD_CLUSTER_ROLE_OBSERVER;
    else if (strcmp(role_text, "operator") == 0) role = OPENCLOUD_CLUSTER_ROLE_OPERATOR;
    else {
        (void)fprintf(stderr, "Unknown role; use worker, observer, or operator.\n");
        return 2;
    }
    if (opencloud_cluster_set_peer_role(&cluster, node_id, role) != OPENCLOUD_CLUSTER_OK) {
        (void)fprintf(stderr, "Unable to update role for approved peer.\n");
        return 1;
    }
    if (opencloud_cluster_trust_save(trust_path, &cluster) != OPENCLOUD_CLUSTER_OK) {
        (void)fprintf(stderr, "Unable to save trust registry.\n");
        return 1;
    }
    (void)printf("Set peer '%s' role to %s.\n", node_id, cluster_role_label(role));
    return 0;
}

static int cluster_list_command(const char *trust_path)
{
    opencloud_cluster cluster;
    size_t i;
    if (trust_path == NULL || opencloud_cluster_trust_load(trust_path, &cluster) != OPENCLOUD_CLUSTER_OK) {
        (void)fprintf(stderr, "Unable to load trust registry.\n");
        return 1;
    }
    for (i = 0U; i < cluster.peer_count; ++i)
        (void)printf("%s %s role=%s\n", cluster.peers[i].node_id,
            cluster.peers[i].fingerprint, cluster_role_label(cluster.peers[i].role));
    return 0;
}

static int run_cluster_serve(int argc, char **argv)
{
    const char *trust = option_value(argc, argv, "--trust");
    const char *identity = option_value(argc, argv, "--identity-dir");
    const char *bundle = option_value(argc, argv, "--trust-bundle");
    const char *inventory = option_value(argc, argv, "--inventory");
    const char *port = option_value(argc, argv, "--port");
    const char *bind_option = option_value(argc, argv, "--bind");
    const char *bind_host = bind_option != NULL ? bind_option : "127.0.0.1";
    const char *timeout_text = option_value(argc, argv, "--timeout");
    unsigned long timeout = 90UL;
    char *end = NULL;
    if (trust == NULL || identity == NULL || bundle == NULL ||
        inventory == NULL || port == NULL) return 2;
    if (timeout_text != NULL) {
        timeout = strtoul(timeout_text, &end, 10);
        if (end == timeout_text || *end != '\0' || timeout == 0UL || timeout > 86400UL)
            return 2;
    }
    keep_running = 1;
    (void)signal(SIGINT, handle_signal);
#ifdef SIGTERM
    (void)signal(SIGTERM, handle_signal);
#endif
    return opencloud_cluster_serve(bind_host, port, identity, trust, bundle,
        inventory, (uint64_t)timeout, should_continue, NULL);
}

static int run_cluster_join(int argc, char **argv)
{
    const char *identity = option_value(argc, argv, "--identity-dir");
    const char *node_id = option_value(argc, argv, "--id");
    const char *host = option_value(argc, argv, "--host");
    const char *port = option_value(argc, argv, "--port");
    const char *cert = option_value(argc, argv, "--coordinator-cert");
    const char *fingerprint = option_value(argc, argv, "--coordinator-fingerprint");
    const char *interval_text = option_value(argc, argv, "--interval");
    unsigned long interval = 15UL;
    char *end = NULL;
    if (identity == NULL || node_id == NULL || host == NULL || port == NULL ||
        cert == NULL || fingerprint == NULL) return 2;
    if (interval_text != NULL) {
        interval = strtoul(interval_text, &end, 10);
        if (end == interval_text || *end != '\0' || interval == 0UL || interval > 3600UL) return 2;
    }
    keep_running = 1;
    (void)signal(SIGINT, handle_signal);
#ifdef SIGTERM
    (void)signal(SIGTERM, handle_signal);
#endif
    return opencloud_cluster_agent_run(host, port, identity, cert, fingerprint,
        node_id, (uint32_t)interval, should_continue, NULL);
}

static void workload_rpc_init(opencloud_workload_rpc_request *request,
                              opencloud_workload_rpc_operation operation)
{
    (void)memset(request, 0, sizeof(*request));
    (void)memcpy(request->magic, "OCLDWR1", 8U);
    request->version = OPENCLOUD_WORKLOAD_RPC_VERSION;
    request->operation = (uint32_t)operation;
}

static int workload_print_record(const opencloud_workload_record *record, int logs)
{
    (void)printf("id=%s state=%s exit_code=%d submitted=%llu started=%llu finished=%llu output_bytes=%llu truncated=%s\n",
        record->spec.workload_id, opencloud_workload_state_name(record->state),
        record->exit_code, (unsigned long long)record->submitted_at,
        (unsigned long long)record->started_at, (unsigned long long)record->finished_at,
        (unsigned long long)record->output_size,
        record->output_truncated ? "yes" : "no");
    if (logs && record->output_size != 0U) {
        (void)fwrite(record->output, 1U, record->output_size, stdout);
        if (record->output[record->output_size - 1U] != '\n') (void)putchar('\n');
    }
    return 0;
}

static int run_workload_command(int argc, char **argv)
{
    const char *socket_path = option_value(argc, argv, "--socket");
    opencloud_workload_rpc_request request;
    opencloud_workload_rpc_response *response;
    opencloud_workload_rpc_operation operation;
    int i;
    if (argc < 3) return 2;
#ifdef _WIN32
    if (strcmp(argv[2], "service") == 0) {
        const char *name = option_value(argc, argv, "--name");
        const char *display = option_value(argc, argv, "--display-name");
        const char *pipe = option_value(argc, argv, "--socket");
        const char *state = option_value(argc, argv, "--state");
        if (name == NULL) name = "OpenCloudWorkloadSupervisor";
        if (argc < 4) return 2;
        if (strcmp(argv[3], "install") == 0) {
            if (pipe == NULL || state == NULL) return 2;
            if (opencloud_windows_service_install(name,
                    display != NULL ? display : "OpenCloud Workload Supervisor",
                    pipe, state) != 0) {
                (void)fprintf(stderr, "Windows Service installation failed. Run elevated and grant NT AUTHORITY\\LocalService access to the state directory.\n");
                return 1;
            }
            (void)printf("Installed Windows Service '%s'. Start it with: sc start %s\n", name, name);
            return 0;
        }
        if (strcmp(argv[3], "uninstall") == 0) {
            if (opencloud_windows_service_uninstall(name) != 0) {
                (void)fprintf(stderr, "Windows Service removal failed.\n");
                return 1;
            }
            (void)printf("Removed Windows Service '%s'.\n", name);
            return 0;
        }
        if (strcmp(argv[3], "run") == 0) {
            if (pipe == NULL || state == NULL) return 2;
            return opencloud_windows_service_run(name, pipe, state);
        }
        return 2;
    }
#endif
    if (strcmp(argv[2], "supervisor") == 0) {
        const char *state_path = option_value(argc, argv, "--state");
        if (socket_path == NULL || state_path == NULL) return 2;
        keep_running = 1;
        (void)signal(SIGINT, handle_signal);
#ifdef SIGTERM
        (void)signal(SIGTERM, handle_signal);
#endif
        return opencloud_workload_supervisor_run(socket_path, state_path,
                                                  should_continue, NULL);
    }
    if (socket_path == NULL) return 2;
    workload_rpc_init(&request, OPENCLOUD_WORKLOAD_RPC_LIST);
    if (strcmp(argv[2], "submit") == 0) {
        opencloud_workload_spec_init(&request.spec);
        operation = OPENCLOUD_WORKLOAD_RPC_SUBMIT;
        for (i = 3; i < argc; ++i) {
            const char *value = NULL;
            if (i + 1 < argc && (strcmp(argv[i], "--id") == 0 ||
                strcmp(argv[i], "--exec") == 0 || strcmp(argv[i], "--workdir") == 0 ||
                strcmp(argv[i], "--arg") == 0 || strcmp(argv[i], "--cpu") == 0 ||
                strcmp(argv[i], "--memory") == 0)) value = argv[++i];
            else continue;
            if (strcmp(argv[i - 1], "--id") == 0) {
                if (strlen(value) >= sizeof(request.spec.workload_id)) return 2;
                (void)strcpy(request.spec.workload_id, value);
            } else if (strcmp(argv[i - 1], "--exec") == 0) {
                if (strlen(value) >= sizeof(request.spec.executable)) return 2;
                (void)strcpy(request.spec.executable, value);
            } else if (strcmp(argv[i - 1], "--workdir") == 0) {
                if (strlen(value) >= sizeof(request.spec.working_directory)) return 2;
                (void)strcpy(request.spec.working_directory, value);
            } else if (strcmp(argv[i - 1], "--arg") == 0) {
                if (request.spec.argument_count >= OPENCLOUD_WORKLOAD_MAX_ARGS ||
                    strlen(value) >= OPENCLOUD_WORKLOAD_ARG_SIZE) return 2;
                (void)strcpy(request.spec.arguments[request.spec.argument_count++], value);
            } else if (strcmp(argv[i - 1], "--cpu") == 0) {
                char *end = NULL; unsigned long n = strtoul(value, &end, 10);
                if (end == value || *end != '\0' || n > UINT32_MAX) return 2;
                request.spec.cpu_time_limit_seconds = (uint32_t)n;
            } else if (strcmp(argv[i - 1], "--memory") == 0) {
                char *end = NULL; unsigned long long n = strtoull(value, &end, 10);
                if (end == value || *end != '\0') return 2;
                request.spec.memory_limit_bytes = (uint64_t)n;
            }
        }
        request.operation = (uint32_t)operation;
    } else if (strcmp(argv[2], "start") == 0) operation = OPENCLOUD_WORKLOAD_RPC_START;
    else if (strcmp(argv[2], "stop") == 0) operation = OPENCLOUD_WORKLOAD_RPC_STOP;
    else if (strcmp(argv[2], "inspect") == 0) operation = OPENCLOUD_WORKLOAD_RPC_INSPECT;
    else if (strcmp(argv[2], "logs") == 0) operation = OPENCLOUD_WORKLOAD_RPC_LOGS;
    else if (strcmp(argv[2], "list") == 0) operation = OPENCLOUD_WORKLOAD_RPC_LIST;
    else if (strcmp(argv[2], "delete") == 0) operation = OPENCLOUD_WORKLOAD_RPC_DELETE;
    else return 2;
    if (strcmp(argv[2], "submit") != 0) {
        request.operation = (uint32_t)operation;
        if (operation != OPENCLOUD_WORKLOAD_RPC_LIST) {
            const char *id = NULL;
            for (i = 3; i < argc; ++i) {
                if (strcmp(argv[i], "--socket") == 0) { ++i; continue; }
                if (argv[i][0] != '-') { id = argv[i]; break; }
            }
            if (id == NULL || strlen(id) >= sizeof(request.workload_id)) return 2;
            (void)strcpy(request.workload_id, id);
        }
    }
    response = (opencloud_workload_rpc_response *)calloc(1U, sizeof(*response));
    if (response == NULL) return 1;
    if (opencloud_workload_client_call(socket_path, &request, response) != 0) {
        (void)fprintf(stderr, "Cannot communicate with workload supervisor at %s\n", socket_path);
        free(response); return 1;
    }
    if (response->result != OPENCLOUD_WORKLOAD_MANAGER_OK) {
        (void)fprintf(stderr, "Workload request failed: %s\n",
            opencloud_workload_manager_result_name((opencloud_workload_manager_result)response->result));
        free(response); return 1;
    }
    for (i = 0; i < (int)response->record_count; ++i)
        (void)workload_print_record(&response->records[i], operation == OPENCLOUD_WORKLOAD_RPC_LOGS);
    if (operation == OPENCLOUD_WORKLOAD_RPC_SUBMIT)
        (void)printf("Workload accepted: %s\n", request.spec.workload_id);
    free(response);
    return 0;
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

    if (argc >= 3 && strcmp(argv[1], "workload") == 0)
        return run_workload_command(argc, argv);

    if (argc >= 3 && strcmp(argv[1], "cluster") == 0) {
        const char *trust = option_value(argc, argv, "--trust");
        if (strcmp(argv[2], "approve") == 0)
            return cluster_approve_command(trust, option_value(argc, argv, "--id"),
                                           option_value(argc, argv, "--fingerprint"));
        if (strcmp(argv[2], "list") == 0) return cluster_list_command(trust);
        if (strcmp(argv[2], "role") == 0)
            return cluster_role_command(trust, option_value(argc, argv, "--id"),
                option_value(argc, argv, "--role"));
        if (strcmp(argv[2], "serve") == 0) return run_cluster_serve(argc, argv);
        if (strcmp(argv[2], "join") == 0) return run_cluster_join(argc, argv);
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
