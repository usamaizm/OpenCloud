#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "opencloud/cluster.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <aclapi.h>
#else
#include <unistd.h>
#endif

int main(void)
{
    opencloud_cluster cluster;
    opencloud_cluster_event event;
    opencloud_cluster_inventory inventory;
    opencloud_cluster_inventory decoded_inventory;
    unsigned char payload[OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE];
    unsigned char inventory_payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE];
    const opencloud_cluster_peer *peer;

    opencloud_cluster_init(&cluster);
    assert(opencloud_cluster_approve_peer(&cluster, "node-b", "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") ==
           OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_approve_peer(&cluster, "node-b", "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") ==
           OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_approve_peer(&cluster, "node-b", "11:22:33") ==
           OPENCLOUD_CLUSTER_ERROR_ARGUMENT);
    assert(opencloud_cluster_approve_peer(&cluster, "node with spaces",
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") ==
        OPENCLOUD_CLUSTER_ERROR_ARGUMENT);
    assert(opencloud_cluster_approve_peer(&cluster, "node-c",
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") ==
        OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH);

    (void)memset(&event, 0, sizeof(event));
    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_JOIN;
    (void)strcpy(event.node_id, "node-unknown");
    (void)strcpy(event.fingerprint, "DD:EE:FF");
    assert(opencloud_cluster_apply(&cluster, &event, "DD:EE:FF", 100U) ==
           OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED);

    (void)strcpy(event.node_id, "node-b");
    (void)strcpy(event.fingerprint, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F");
    assert(opencloud_cluster_apply(&cluster, &event, "wrong-channel-pin", 100U) ==
           OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH);
    assert(opencloud_cluster_set_peer_role(&cluster, "node-b",
        OPENCLOUD_CLUSTER_ROLE_OBSERVER) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_authorize_message(&cluster, "node-b",
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F",
        OPENCLOUD_MESSAGE_CLUSTER_JOIN) == OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED);
    assert(opencloud_cluster_apply(&cluster, &event,
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F",
        100U) == OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED);
    assert(opencloud_cluster_set_peer_role(&cluster, "node-b",
        OPENCLOUD_CLUSTER_ROLE_WORKER) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_apply(&cluster, &event, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F", 100U) ==
           OPENCLOUD_CLUSTER_OK);

    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE);
    assert(peer->last_seen_seconds == 100U);

    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT;
    assert(opencloud_cluster_apply(&cluster, &event, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F", 110U) ==
           OPENCLOUD_CLUSTER_OK);
    opencloud_cluster_expire(&cluster, 120U, 10U);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE);
    opencloud_cluster_expire(&cluster, 121U, 10U);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_STALE);

    assert(opencloud_cluster_apply(&cluster, &event, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F", 122U) ==
           OPENCLOUD_CLUSTER_OK);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE);

    (void)memset(&inventory, 0, sizeof(inventory));
    (void)strcpy(inventory.node_id, "node-b");
    (void)strcpy(inventory.fingerprint, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F");
    (void)strcpy(inventory.operating_system, "Linux");
    (void)strcpy(inventory.architecture, "x86_64");
    inventory.logical_cpu_count = 8U;
    inventory.memory_bytes = 17179869184ULL;
    assert(opencloud_cluster_inventory_encode(&inventory, inventory_payload,
        sizeof(inventory_payload)) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_inventory_decode(inventory_payload,
        sizeof(inventory_payload), &decoded_inventory) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_inventory_apply(&cluster, &decoded_inventory,
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_inventory_apply(&cluster, &decoded_inventory,
        "wrong-channel-pin") == OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH);
    assert(opencloud_cluster_set_peer_role(&cluster, "node-b",
        OPENCLOUD_CLUSTER_ROLE_OBSERVER) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_inventory_apply(&cluster, &decoded_inventory,
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") ==
        OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED);
    assert(opencloud_cluster_set_peer_role(&cluster, "node-b",
        OPENCLOUD_CLUSTER_ROLE_WORKER) == OPENCLOUD_CLUSTER_OK);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->logical_cpu_count == 8U);
    assert(peer != NULL && peer->memory_bytes == 17179869184ULL);
    assert(peer != NULL && strcmp(peer->operating_system, "Linux") == 0);

    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_LEAVE;
    assert(opencloud_cluster_apply(&cluster, &event, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F", 130U) ==
           OPENCLOUD_CLUSTER_OK);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_OFFLINE);

    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_JOIN;
    assert(opencloud_cluster_event_encode(&event, payload, sizeof(payload)) ==
           OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_event_decode(event.message_type, payload,
           sizeof(payload), &event) == OPENCLOUD_CLUSTER_OK);
    assert(strcmp(event.node_id, "node-b") == 0);
    assert(strcmp(event.fingerprint, "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") == 0);
    assert(opencloud_cluster_event_decode(event.message_type, payload, 3U, &event) ==
           OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
    (void)memset(payload, 'X', sizeof(payload));
    assert(opencloud_cluster_event_decode(event.message_type, payload,
           sizeof(payload), &event) == OPENCLOUD_CLUSTER_ERROR_PROTOCOL);

    (void)strcpy(cluster.peers[0].fingerprint,
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F");
    (void)remove("opencloud-cluster-snapshot.db.tmp");
    (void)remove("opencloud-cluster-snapshot.db");
    assert(opencloud_cluster_snapshot_save("opencloud-cluster-snapshot.db", &cluster) ==
        OPENCLOUD_CLUSTER_OK);
    {
        opencloud_cluster snapshot;
        opencloud_cluster_init(&snapshot);
        assert(opencloud_cluster_approve_peer(&snapshot, "node-b",
            "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F") ==
            OPENCLOUD_CLUSTER_OK);
        assert(opencloud_cluster_snapshot_load("opencloud-cluster-snapshot.db", &snapshot) ==
            OPENCLOUD_CLUSTER_OK);
        assert(snapshot.peers[0].logical_cpu_count == 8U);
        assert(snapshot.peers[0].memory_bytes == 17179869184ULL);
        assert(strcmp(snapshot.peers[0].operating_system, "Linux") == 0);
        /* A recovered coordinator must not treat a prior process's lease as live. */
        snapshot.peers[0].state = OPENCLOUD_CLUSTER_PEER_ONLINE;
        snapshot.peers[0].last_seen_seconds = 987654U;
        opencloud_cluster_recover(&snapshot);
        assert(snapshot.peers[0].state == OPENCLOUD_CLUSTER_PEER_APPROVED);
        assert(snapshot.peers[0].last_seen_seconds == 0U);
        assert(snapshot.peers[0].logical_cpu_count == 8U);
        assert(strcmp(snapshot.peers[0].operating_system, "Linux") == 0);
#if defined(_WIN32)
        assert(SetNamedSecurityInfoA("opencloud-cluster-snapshot.db", SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION, NULL, NULL, NULL, NULL) == ERROR_SUCCESS);
        assert(opencloud_cluster_snapshot_load("opencloud-cluster-snapshot.db", &snapshot) ==
            OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
#else
        (void)remove("opencloud-cluster-snapshot-link.db");
        assert(symlink("opencloud-cluster-snapshot.db",
            "opencloud-cluster-snapshot-link.db") == 0);
        assert(opencloud_cluster_snapshot_load("opencloud-cluster-snapshot-link.db", &snapshot) ==
            OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
        assert(remove("opencloud-cluster-snapshot-link.db") == 0);
#endif
        /* Saving over an existing destination must replace it without a gap. */
        assert(opencloud_cluster_snapshot_save("opencloud-cluster-snapshot.db", &cluster) ==
            OPENCLOUD_CLUSTER_OK);
        {
            FILE *invalid = fopen("opencloud-cluster-snapshot.db", "w");
            assert(invalid != NULL);
            assert(fprintf(invalid,
                "node-b|%s|Linux|x86_64|8|17179869184\n"
                "node-b|%s|Linux|x86_64|8|17179869184\n",
                cluster.peers[0].fingerprint, cluster.peers[0].fingerprint) > 0);
            assert(fclose(invalid) == 0);
            assert(opencloud_cluster_snapshot_load("opencloud-cluster-snapshot.db", &snapshot) ==
                OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
            assert(opencloud_cluster_snapshot_save("opencloud-cluster-snapshot.db", &cluster) ==
                OPENCLOUD_CLUSTER_OK);
        }
    }
    (void)remove("opencloud-cluster-snapshot.db");
    (void)remove("opencloud-trust-test.db.tmp");
    (void)remove("opencloud-trust-test.db");
    assert(opencloud_cluster_set_peer_role(&cluster, "node-b",
        OPENCLOUD_CLUSTER_ROLE_OBSERVER) == OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_trust_save("opencloud-trust-test.db", &cluster) == OPENCLOUD_CLUSTER_OK);
    {
        opencloud_cluster loaded;
        FILE *invalid;
        opencloud_cluster_init(&loaded);
        assert(opencloud_cluster_trust_load("opencloud-trust-test.db", &loaded) == OPENCLOUD_CLUSTER_OK);
        assert(loaded.peer_count == 1U);
        assert(strcmp(loaded.peers[0].node_id, "node-b") == 0);
        assert(strcmp(loaded.peers[0].fingerprint, cluster.peers[0].fingerprint) == 0);
        assert(loaded.peers[0].role == OPENCLOUD_CLUSTER_ROLE_OBSERVER);
#if defined(_WIN32)
        /* A null DACL is unsafe and must be rejected by the trust loader. */
        assert(SetNamedSecurityInfoA("opencloud-trust-test.db", SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION, NULL, NULL, NULL, NULL) == ERROR_SUCCESS);
        assert(opencloud_cluster_trust_load("opencloud-trust-test.db", &loaded) ==
            OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
#else
        /* A symlink must not be accepted as the trust file itself. */
        (void)remove("opencloud-trust-link.db");
        assert(symlink("opencloud-trust-test.db", "opencloud-trust-link.db") == 0);
        assert(opencloud_cluster_trust_load("opencloud-trust-link.db", &loaded) ==
            OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
        assert(remove("opencloud-trust-link.db") == 0);
#endif
        /* Replacing an existing trust file must preserve atomic replacement semantics. */
        assert(opencloud_cluster_trust_save("opencloud-trust-test.db", &cluster) ==
            OPENCLOUD_CLUSTER_OK);
        opencloud_cluster_init(&loaded);
        assert(opencloud_cluster_trust_load("opencloud-trust-test.db", &loaded) ==
            OPENCLOUD_CLUSTER_OK);
        assert(loaded.peers[0].role == OPENCLOUD_CLUSTER_ROLE_OBSERVER);
        invalid = fopen("opencloud-trust-test.db", "w");
        assert(invalid != NULL);
        assert(fprintf(invalid, "OCLDTRUST2\nnode-b=%s|root\n",
            cluster.peers[0].fingerprint) > 0);
        assert(fclose(invalid) == 0);
        assert(opencloud_cluster_trust_load("opencloud-trust-test.db", &loaded) ==
            OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
        invalid = fopen("opencloud-trust-test.db", "w");
        assert(invalid != NULL);
        assert(fprintf(invalid, "node-b=%s\n", cluster.peers[0].fingerprint) > 0);
        assert(fclose(invalid) == 0);
        assert(opencloud_cluster_trust_load("opencloud-trust-test.db", &loaded) ==
            OPENCLOUD_CLUSTER_OK);
        assert(loaded.peers[0].role == OPENCLOUD_CLUSTER_ROLE_WORKER);
    }
    (void)remove("opencloud-trust-test.db");
    (void)puts("OpenCloud cluster membership tests passed.");
    return 0;
}
