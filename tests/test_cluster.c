#include "opencloud/cluster.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    opencloud_cluster cluster;
    opencloud_cluster_event event;
    unsigned char payload[OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE];
    const opencloud_cluster_peer *peer;

    opencloud_cluster_init(&cluster);
    assert(opencloud_cluster_approve_peer(&cluster, "node-b", "AA:BB:CC") ==
           OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_approve_peer(&cluster, "node-b", "AA:BB:CC") ==
           OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_approve_peer(&cluster, "node-b", "11:22:33") ==
           OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH);

    (void)memset(&event, 0, sizeof(event));
    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_JOIN;
    (void)strcpy(event.node_id, "node-unknown");
    (void)strcpy(event.fingerprint, "DD:EE:FF");
    assert(opencloud_cluster_apply(&cluster, &event, "DD:EE:FF", 100U) ==
           OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED);

    (void)strcpy(event.node_id, "node-b");
    (void)strcpy(event.fingerprint, "AA:BB:CC");
    assert(opencloud_cluster_apply(&cluster, &event, "wrong-channel-pin", 100U) ==
           OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH);
    assert(opencloud_cluster_apply(&cluster, &event, "AA:BB:CC", 100U) ==
           OPENCLOUD_CLUSTER_OK);

    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE);
    assert(peer->last_seen_seconds == 100U);

    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT;
    assert(opencloud_cluster_apply(&cluster, &event, "AA:BB:CC", 110U) ==
           OPENCLOUD_CLUSTER_OK);
    opencloud_cluster_expire(&cluster, 120U, 10U);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE);
    opencloud_cluster_expire(&cluster, 121U, 10U);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_STALE);

    assert(opencloud_cluster_apply(&cluster, &event, "AA:BB:CC", 122U) ==
           OPENCLOUD_CLUSTER_OK);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE);

    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_LEAVE;
    assert(opencloud_cluster_apply(&cluster, &event, "AA:BB:CC", 130U) ==
           OPENCLOUD_CLUSTER_OK);
    peer = opencloud_cluster_find(&cluster, "node-b");
    assert(peer != NULL && peer->state == OPENCLOUD_CLUSTER_PEER_OFFLINE);

    event.message_type = OPENCLOUD_MESSAGE_CLUSTER_JOIN;
    assert(opencloud_cluster_event_encode(&event, payload, sizeof(payload)) ==
           OPENCLOUD_CLUSTER_OK);
    assert(opencloud_cluster_event_decode(event.message_type, payload,
           sizeof(payload), &event) == OPENCLOUD_CLUSTER_OK);
    assert(strcmp(event.node_id, "node-b") == 0);
    assert(strcmp(event.fingerprint, "AA:BB:CC") == 0);
    assert(opencloud_cluster_event_decode(event.message_type, payload, 3U, &event) ==
           OPENCLOUD_CLUSTER_ERROR_PROTOCOL);
    (void)memset(payload, 'X', sizeof(payload));
    assert(opencloud_cluster_event_decode(event.message_type, payload,
           sizeof(payload), &event) == OPENCLOUD_CLUSTER_ERROR_PROTOCOL);

    (void)strcpy(cluster.peers[0].fingerprint,
        "00:01:02:03:04:05:06:07:08:09:0A:0B:0C:0D:0E:0F:10:11:12:13:14:15:16:17:18:19:1A:1B:1C:1D:1E:1F");
    (void)remove("opencloud-trust-test.db.tmp");
    (void)remove("opencloud-trust-test.db");
    assert(opencloud_cluster_trust_save("opencloud-trust-test.db", &cluster) == OPENCLOUD_CLUSTER_OK);
    {
        opencloud_cluster loaded;
        opencloud_cluster_init(&loaded);
        assert(opencloud_cluster_trust_load("opencloud-trust-test.db", &loaded) == OPENCLOUD_CLUSTER_OK);
        assert(loaded.peer_count == 1U);
        assert(strcmp(loaded.peers[0].node_id, "node-b") == 0);
        assert(strcmp(loaded.peers[0].fingerprint, cluster.peers[0].fingerprint) == 0);
    }
    (void)remove("opencloud-trust-test.db");
    (void)puts("OpenCloud cluster membership tests passed.");
    return 0;
}
