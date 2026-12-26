# Cluster Session Security Design

**Status:** The challenge-bound session envelope, coordinator/agent handshake, versioned peer-role registry, and fail-closed membership/inventory authorization passed the full Ubuntu GCC/Clang, macOS Clang, and Windows MSVC CI matrix in run 51913561676. Follow-up tests for replaying each legacy message type across reconnects, plus atomic trust/snapshot replacement on Windows, are queued for validation on the latest commits. Remote workload-control messages remain disabled.

## Security goals

The cluster service must reject application frames copied from an earlier TLS connection, even when the same approved certificate reconnects. It must also distinguish authentication (which certificate established the channel) from authorization (which operations that node may perform).

The coordinator's operator-managed trust registry remains the source of node identity approval. TLS certificate authentication alone does not grant administrative authority.

## Threat boundaries

This design addresses replay of previously valid cluster application frames across reconnects, duplicate/reordered frames within a session, and unauthorized message types from an authenticated but insufficiently privileged peer.

It does not protect a compromised node or private key, prevent an authorized worker from lying about its own inventory, provide Byzantine consensus, or make the coordinator highly available. TLS continues to protect confidentiality and integrity in transit. The protocol challenge is not a replacement for TLS.

## Versioned session envelope

The legacy cluster message payloads were version-1 fixed-width records with no freshness field. The current implementation now wraps every coordinator/agent application payload in a per-TLS-connection session envelope:

| Field | Size | Purpose |
|---|---:|---|
| Envelope version | 2 bytes | Fixed version 1, network byte order; unknown versions are rejected |
| Session challenge | 32 bytes | Coordinator-generated cryptographically random value, unique per accepted TLS connection |
| Sequence number | 8 bytes | Unsigned monotonically increasing per-direction message counter, network byte order |
| Application payload | bounded | Existing JOIN, HEARTBEAT, LEAVE, or INVENTORY payload |

The coordinator generates the challenge with OpenSSL RAND_bytes() only after mutual TLS authentication succeeds. It sends a dedicated challenge control frame before accepting any cluster application frame. The agent receives and adopts that exact challenge before sending application data. The current implementation exposes this primitive in `include/opencloud/cluster_session.h` and `src/cluster/session.c`, and applies it to the concurrent and single-peer coordinator paths plus the reconnecting agent.

Every agent-to-coordinator application frame carries the challenge and its next sequence number. The coordinator verifies the challenge in constant time and requires the sequence to be exactly the next expected value for that session. It rejects duplicate, skipped, or out-of-order frames and closes the session on failure. Sequence state is per connection and starts from a specified initial value; it is never trusted from the peer and need not be persisted across restarts.

The challenge must be included in every application frame, not merely the first JOIN. Otherwise an old HEARTBEAT, LEAVE, or INVENTORY frame could be replayed after a fresh connection. A challenge is bound to the TLS session that received it; a captured old envelope cannot be accepted under a new challenge. A new challenge is generated for every reconnect, including replacement of an existing peer session.

Challenge generation failure is fatal to that connection. There is no predictable fallback, timestamp-only freshness, or reuse of a previous challenge. The challenge and sequence fields have fixed sizes and are checked before application payload decoding. Legacy unwrapped cluster frames are rejected; the coordinator does not silently downgrade to the old protocol.

The session API has independent counters for both directions and unit tests exercise them. The current coordinator does not yet send application messages to agents; any future server-to-agent messages must use the same envelope. This keeps replay and ordering rules symmetric.

## Authorization roles

Authentication resolves the TLS certificate fingerprint to exactly one approved node ID. Authorization checks a locally configured role and a per-message permission table. The trust registry now uses the OCLDTRUST2 header and stores role names with each approved identity. Legacy headerless trust files migrate to the least-privileged worker role when loaded; the next save writes OCLDTRUST2. The initial roles are deliberately narrow:

- worker: may JOIN, HEARTBEAT, LEAVE, and submit its own INVENTORY only.
- observer: cannot change membership or inventory; no read-only network message types are implemented yet.
- operator: reserved for separately authenticated operator tooling; currently has no network message permissions.

Unknown roles and unknown message types fail closed. The core membership and inventory apply functions enforce the worker role, so callers cannot bypass authorization by skipping the service dispatcher. A worker may not claim another node ID, change its own role, approve peers, mutate trust, or invoke workload lifecycle operations. Role assignment is local coordinator policy, not a role asserted in a network payload. The trust/authorization file format is versioned and strict, and rejects duplicate identities or unknown role names. POSIX trust files are created with mode 0600 and the loader requires a regular, non-symlink file owned by the effective user with no group/world permission bits. On Windows, trust registries and inventory snapshots are created with a protected DACL granting full access only to the current user and LocalSystem; the loader verifies the owner, protected DACL, exact allowed principals, and rejects directory/reparse-point targets. The parent directory path must still be protected against untrusted writes because path replacement and temporary-file creation depend on directory integrity. POSIX save/load also rejects an immediately group/world-writable parent unless it has the sticky bit; operators should protect every path component, not just the final directory.

Remote workload control requires a separate authorization review and explicit permissions for submit, start, stop, inspect, logs, and delete. No role receives those permissions by default. Workload requests must additionally be scoped to an approved target node and validated workload specification; arbitrary shell strings remain prohibited.

## Migration and compatibility

The current cluster service is an early protocol implementation with no capability negotiation. The session envelope carries its own explicit version and rejects unknown versions; legacy unwrapped application frames are rejected. There is no silent downgrade or compatibility mode.

The trust registry migration preserves existing approved certificate fingerprints while assigning the least-privileged worker role. Legacy files are read without rewriting them; the next explicit trust save writes OCLDTRUST2. POSIX uses same-directory rename-based replacement. Windows converts the UTF-8 paths to UTF-16 and uses `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`, avoiding the previous remove-then-rename gap. The temporary file is created exclusively before replacement. Atomic replacement is combined with restrictive file ACLs; operators must still restrict the parent-directory ACL. Malformed or ambiguous records are rejected, including duplicate node records in inventory snapshots and invalid peer IDs or certificate fingerprint formats at approval.

## Implementation and remaining work

Implemented in the current branch: 32-byte cryptographic challenge generation, challenge exchange over the authenticated TLS channel, a 42-byte versioned envelope (2-byte version, 32-byte challenge, 8-byte sequence), constant-time challenge comparison, strict per-connection receive sequencing, and wrapping of JOIN, HEARTBEAT, LEAVE, and INVENTORY on both coordinator receive paths. A focused unit test covers duplicate sequence rejection and replay across a new challenge. The existing cluster service integration test exercises the real TLS coordinator/agent exchange. Also implemented: worker/observer/operator roles, OCLDTRUST2 persistence, legacy trust-file migration to worker, and core-level rejection of unauthorized membership and inventory operations. The session and role implementation passed the full CI matrix in run 51913561676. The additional per-message replay regression cases and the latest Windows atomic-replacement changes still require their queued CI runs to pass.

Still outstanding: a formal protocol version negotiation/catalogue; symmetric server-to-agent sequence use when server-originated application messages are introduced; comprehensive fault-injection tests for challenge generation failure and malformed envelopes; and a separate authorization review before any future remote workload-control messages.

## Required tests before marking complete

1. A fresh TLS connection receives a fresh 32-byte challenge.
2. A captured old JOIN, HEARTBEAT, LEAVE, and INVENTORY envelope is rejected on a new connection.
3. A wrong challenge, truncated envelope, duplicate sequence, skipped sequence, and out-of-order sequence are rejected before membership or inventory mutation.
4. Challenge generation failure aborts the connection.
5. Reconnect and authenticated session replacement use a new challenge and reset only that session's counters.
6. An authenticated worker cannot send unknown or operator-only message types.
7. Role assignment survives trust-registry save/load and migration; malformed roles fail closed.
8. Existing two-worker reconnect, heartbeat lease, periodic inventory refresh, and shutdown integration tests continue to pass on POSIX and Windows.

## Remaining implementation order

1. Complete the cross-platform CI matrix for the envelope, TLS handshake, trust registry migration, role checks, and CLI.
2. Add fault-injection tests for challenge-generation failure, malformed envelopes, skipped sequence numbers, and captured old message types across reconnects.
3. Add formal protocol capability negotiation and server-to-agent sequence use before introducing coordinator-originated application messages.
4. Perform a separate authorization and threat-model review before designing any remote workload-control messages.

Until the full matrix and remaining negative tests pass, treat the cluster service as a development membership and inventory transport—not a production remote-administration plane.


## Trust registry role format

The current version-2 trust registry is strict text with a header and one identity per line:

```text
OCLDTRUST2
worker-a=AA:BB:...:FF|worker
observer-a=11:22:...:99|observer
```

The fingerprints shown above are illustrative only. Supported role names are exactly `worker`, `observer`, and `operator`. Operators should edit the owner-protected trust file only while the coordinator is stopped, preserve the exact format, and restrict the file to the coordinator account. A legacy headerless `node-id=fingerprint` file loads with every identity assigned `worker`; the next trust save rewrites it in version 2. Unknown roles, duplicate node IDs, malformed records, and extra fields are rejected.


## Coordinator restart and recovery

The coordinator restores the operator-approved trust registry first, then loads the last-known inventory snapshot only for identities already present in that registry. Before opening the listener it calls `opencloud_cluster_recover()`: every peer's volatile state becomes `APPROVED` and its monotonic `last_seen_seconds` is cleared. Last-known OS, architecture, CPU, and memory inventory is retained for display and future scheduling inputs, but is not evidence that a worker is currently connected. No TCP/TLS connection, session challenge, sequence counter, or heartbeat lease survives a coordinator process restart. Workers must establish a new mutually authenticated TLS connection, complete a fresh challenge handshake, and send JOIN before inventory updates or heartbeat activity are accepted. This is single-coordinator process recovery, not high availability or consensus; concurrent coordinators sharing these files are unsupported.

A unit test seeds an ONLINE peer with a nonzero monotonic timestamp, invokes recovery, and verifies the peer returns to APPROVED with a cleared timestamp while its last-known inventory remains intact. The POSIX cluster-service integration test also stops and restarts the coordinator while agents remain active, then exercises their reconnect and fresh session handshake.
