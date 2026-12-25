#include <assert.h>
#include <stdio.h>
#include <string.h>
#if defined(_WIN32)
#include <openssl/applink.c>
#endif
#if defined(_WIN32)
#include <direct.h>
#define oc_mkdir(path, mode) _mkdir(path)
#define oc_rmdir _rmdir
#else
#include <sys/stat.h>
#include <unistd.h>
#define oc_mkdir mkdir
#define oc_rmdir rmdir
#endif

#include "opencloud/config.h"
#include "opencloud/identity.h"
#include "opencloud/node.h"
#include "opencloud/platform.h"
#include "opencloud/version.h"

static void test_version(void)
{
    assert(strcmp(opencloud_version(), "0.1.0") == 0);
}

static void test_platform_info(void)
{
    const opencloud_platform_info info = opencloud_get_platform_info();
    assert(info.operating_system != NULL && info.operating_system[0] != '\0');
    assert(info.architecture != NULL && info.architecture[0] != '\0');
    assert(info.compiler != NULL && info.compiler[0] != '\0');
}

static void test_node_lifecycle(void)
{
    opencloud_node_config config;
    opencloud_node node;
    opencloud_node_config_init(&config);
    assert(strcmp(config.node_id, "local-node") == 0);
    assert(opencloud_node_init(&node, &config) == OPENCLOUD_NODE_OK);
    assert(node.state == OPENCLOUD_NODE_STATE_INITIALIZED);
    assert(node.capabilities.logical_cpu_count ==
           node.capabilities.platform.logical_cpu_count);
    assert(node.capabilities.memory_bytes ==
           node.capabilities.platform.physical_memory_bytes);
    assert(opencloud_node_start(&node) == OPENCLOUD_NODE_OK);
    assert(opencloud_node_start(&node) == OPENCLOUD_NODE_ERROR_INVALID_STATE);
    assert(opencloud_node_stop(&node) == OPENCLOUD_NODE_OK);
    assert(opencloud_node_stop(&node) == OPENCLOUD_NODE_ERROR_INVALID_STATE);
    assert(opencloud_node_start(&node) == OPENCLOUD_NODE_OK);
    assert(opencloud_node_stop(&node) == OPENCLOUD_NODE_OK);
}

static void test_config_round_trip(void)
{
    const char *path = "opencloud-test-config.tmp";
    opencloud_node_config original;
    opencloud_node_config loaded;
    opencloud_node_config_init(&original);
    (void)strcpy(original.node_id, "test-node-01");
    (void)strcpy(original.node_name, "Test Node");
    original.heartbeat_interval_seconds = 7U;
    assert(opencloud_config_save(path, &original) == OPENCLOUD_CONFIG_OK);
    assert(opencloud_config_load(path, &loaded) == OPENCLOUD_CONFIG_OK);
    assert(strcmp(loaded.node_id, original.node_id) == 0);
    assert(strcmp(loaded.node_name, original.node_name) == 0);
    assert(loaded.heartbeat_interval_seconds == 7U);
    (void)remove(path);
}

static void test_invalid_config(void)
{
    opencloud_node_config config;
    opencloud_node node;
    opencloud_node_config_init(&config);
    config.heartbeat_interval_seconds = 0U;
    assert(opencloud_node_init(&node, &config) == OPENCLOUD_NODE_ERROR_INVALID_CONFIG);
    assert(opencloud_config_save("invalid.tmp", &config) == OPENCLOUD_CONFIG_ERROR_INVALID);
    assert(opencloud_node_init(NULL, &config) == OPENCLOUD_NODE_ERROR_INVALID_ARGUMENT);
}

static void test_identity_provisioning(void)
{
    const char *directory = "opencloud-identity-test";
    char fingerprint[OPENCLOUD_IDENTITY_FINGERPRINT_MAX];
    (void)oc_rmdir(directory);
    assert(oc_mkdir(directory, 0700) == 0);
    assert(opencloud_identity_create(directory, "test-node") == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_fingerprint(directory, fingerprint, sizeof(fingerprint)) == OPENCLOUD_IDENTITY_OK);
    assert(opencloud_identity_create(directory, "test-node") == OPENCLOUD_IDENTITY_ERROR_EXISTS);
    assert(strlen(fingerprint) == 95U);
    assert(remove("opencloud-identity-test/node-key.pem") == 0);
    assert(remove("opencloud-identity-test/node-cert.pem") == 0);
    assert(oc_rmdir(directory) == 0);
}

int main(void)
{
    test_version();
    test_platform_info();
    test_node_lifecycle();
    test_config_round_trip();
    test_invalid_config();
    test_identity_provisioning();
    (void)puts("OpenCloud core tests passed.");
    return 0;
}
