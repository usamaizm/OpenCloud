# Mutual-TLS Node Transport and Protocol

**Status:** The repository now provides a blocking TCP socket helper, a TLS 1.3 mutual-authentication channel, and a bounded version-1 message framing layer. POSIX integration tests cover multi-certificate TLS trust bundles and a live coordinator with two concurrent worker agents. Cluster unit tests cover membership, inventory validation, and persistent snapshots.

## TCP sockets

`opencloud_tcp_listen(host, service, backlog, &listener)` creates a blocking IPv4/IPv6 listener. Pass a null host to bind all local interfaces. `opencloud_tcp_accept()` accepts one connection, and `opencloud_tcp_connect()` makes a blocking outbound connection. Returned sockets are owned by the caller and must be closed with `opencloud_tcp_close()`.

These helpers do not yet implement nonblocking operation, connect/accept deadlines, cancellation, connection pooling, reconnect policy, or graceful server shutdown coordination. A production daemon should bind only to an explicitly configured interface and apply firewall policy.

## Trust setup

Each node provisions its own identity:

```sh
mkdir -p ./node-a-identity ./node-b-identity
chmod 700 ./node-a-identity ./node-b-identity
opencloud identity init --dir ./node-a-identity --id node-a
opencloud identity init --dir ./node-b-identity --id node-b
opencloud identity fingerprint --dir ./node-a-identity
opencloud identity fingerprint --dir ./node-b-identity
```

Exchange only the public `node-cert.pem` files and their SHA-256 fingerprints through an independent trusted channel. Each peer must keep its own private key secret. Never trust a certificate or fingerprint received only over the connection being authenticated.

Newly generated identity certificates carry CA:TRUE and keyCertSign/digitalSignature extensions so they can be used as explicitly provisioned trust anchors. The certificates remain self-signed and are not automatically trusted.

## TLS channel

The `opencloud_tls_channel_accept()` and `opencloud_tls_channel_connect()` functions wrap an already-connected TCP socket. Both sides present their own certificate and private key, load the other side's certificate as a trust anchor, require peer authentication, and compare the presented certificate's SHA-256 fingerprint against the operator-provided pin. The multi-peer coordinator uses `opencloud_tls_channel_accept_bundle()` to validate against a PEM bundle and returns the authenticated fingerprint for approved-registry lookup. TLS 1.3 is required.

The channel leaves socket creation, timeouts, reconnect policy, and socket ownership to the caller. The TLS wrapper currently requires the socket value to fit the descriptor accepted by OpenSSL's `SSL_set_fd`; validate this on platforms where native socket handles may be wider than an int.

## Versioned framing

Protocol version 1 uses a fixed 12-byte header:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | ASCII magic `OCLD` |
| 4 | 2 | protocol version (network byte order) |
| 6 | 2 | nonzero message type (network byte order) |
| 8 | 4 | payload length (network byte order) |

Payloads are limited to 1 MiB. `opencloud_protocol_receive()` writes into a caller-provided buffer and never allocates based on an untrusted length. It reads the full header and payload even when TLS splits them across multiple reads. The caller must provide enough buffer capacity. Unknown message types are left to the application layer to reject.

## Tests

On POSIX systems, CTest runs `opencloud_transport_tests` to validate multi-certificate TLS trust bundles and `opencloud_cluster_service_tests` to start a coordinator plus two concurrent agents, verify JOIN/heartbeat processing, exercise a periodic inventory refresh, and reload their persisted inventories. The Windows CI job builds the portable TCP and threaded coordinator code; these end-to-end integration tests are currently POSIX-only.

## Remaining limitations

- The coordinator is a blocking listener with one worker thread per approved peer (maximum 64); it is not an asynchronous event loop.
- No protocol message catalogue, version negotiation, request correlation, or application authorization.
- No automatic enrollment, certificate rotation, revocation, or automated trust-bundle refresh; operators manage the registry and PEM bundle.
- No nonblocking I/O, outbound connect deadlines, rate limiting, backpressure, or audit logging. The agent has bounded reconnect/backoff.
- No replay protection, role-based authorization, or production-grade service manager integration.
- Inventory snapshots persist locally; no workload control messages are implemented.
- A TLS-authenticated peer is not automatically authorized to perform administrative actions.

Do not expose remote management until enrollment, authorization, message semantics, rate limits, audit logging, and lifecycle behavior are implemented and reviewed.


## Cluster membership protocol (initial core)

The cluster core defines four version-1 message types: JOIN (0x0101), HEARTBEAT (0x0102), LEAVE (0x0103), and INVENTORY (0x0104). Each carries a fixed 160-byte payload: a 64-byte NUL-padded node ID followed by a 96-byte NUL-padded certificate fingerprint. This avoids dynamic allocation and gives deterministic payload bounds.

A coordinator must approve a node ID and its fingerprint locally before JOIN is accepted. Applying a message also requires the caller to supply the fingerprint pinned during the TLS handshake; the payload fingerprint must match both that authenticated channel fingerprint and the coordinator's approved record. This prevents an authenticated peer from claiming another approved node's identity in the message body.

JOIN marks the approved peer ONLINE. HEARTBEAT refreshes its last-seen monotonic timestamp and can revive a STALE peer. LEAVE marks it OFFLINE. The coordinator accept loop periodically invokes `opencloud_cluster_expire()` with a monotonic clock value and heartbeat lease; peers beyond the lease become STALE. Use a monotonic clock, not wall-clock time.

The live membership table is an in-memory fixed-capacity registry (64 peers), protected by the coordinator's service mutex but not replicated. Approved node IDs and certificate fingerprints persist separately through the strict trust-registry file API. The multi-peer service loads that registry and dispatches concurrent authenticated connections. Inventory fields are persisted separately; ONLINE/STALE state is not restored across restarts. There is no quorum, leader election, coordinator failover, or replay protection yet.


## Coordinator operation

The earlier single-peer command has been replaced by the multi-peer service documented below. Use the trust-bundle workflow for all new deployments.

## Multi-peer coordinator and inventory snapshots

The coordinator now serves multiple approved workers in one process. Build a PEM trust bundle containing the public certificate for every approved worker (one PEM certificate per node). The trust registry and certificate bundle must describe the same identities:

```sh
cat ./worker-a/node-cert.pem ./worker-b/node-cert.pem > ./peer-bundle.pem
chmod 600 ./peer-bundle.pem

opencloud cluster approve --trust ./cluster-trust.db --id worker-a --fingerprint '<worker-a SHA-256 fingerprint>'
opencloud cluster approve --trust ./cluster-trust.db --id worker-b --fingerprint '<worker-b SHA-256 fingerprint>'

opencloud cluster serve --trust ./cluster-trust.db --trust-bundle ./peer-bundle.pem --inventory ./inventory.db --identity-dir ./coordinator-identity --bind 127.0.0.1 --port 7443 --timeout 90
```

Each worker uses the same coordinator certificate/fingerprint and its own node identity:

```sh
opencloud cluster join --identity-dir ./worker-a --id worker-a --host 127.0.0.1 --port 7443 --coordinator-cert ./coordinator-identity/node-cert.pem --coordinator-fingerprint '<coordinator fingerprint>' --interval 15
```

Repeat the join command for each approved worker. The coordinator authenticates the TLS client against the PEM bundle, obtains the certificate fingerprint from the completed handshake, and maps that fingerprint to the locally approved node ID. The message's node ID and fingerprint must still match this authenticated identity. Each node may have one active session; up to 64 peers are handled concurrently by a bounded thread-per-peer dispatcher. The coordinator expires leases from its accept loop, so idle peer threads do not own membership timing.

Inventory snapshots are stored separately from the trust registry in a strict text file. They are atomically replaced and owner-only on POSIX; Windows operators must secure the containing directory and NTFS ACLs. The coordinator restores inventory only when the saved node ID and fingerprint still match an approved identity. Live ONLINE/STALE state is intentionally not restored after restart; peers must reconnect and JOIN again.

The agent reconnects after transport failure using exponential backoff capped at 30 seconds. It sends inventory immediately after JOIN, then refreshes it every five heartbeat intervals, capped at one hour, so updated capability readings are persisted without requiring reconnect. A coordinator shutdown interrupts active peer sockets so worker threads can exit. TLS handshakes are bounded by a short socket timeout; established peer reads use the heartbeat lease timeout so ordinary heartbeat intervals do not cause idle disconnects.

This remains an early control-plane implementation: no nonblocking event loop, connect deadline, authorization roles, replay protection, inventory version negotiation, coordinator failover, or workload control plane. A trust bundle is a local operator-managed file; certificate enrollment and rotation are not automated.


## Replay protection and authorization design

The current cluster protocol does not yet provide replay protection or authorization roles. The required next protocol revision is specified in [Cluster Session Security](CLUSTER_SESSION_SECURITY.md): fresh per-connection cryptographic challenges, challenge-bound application envelopes, per-direction sequence validation, and least-privilege local peer roles. This is a design document, not an implemented security feature. Do not expose remote workload control until its required tests pass.


### TLS socket write behavior

On POSIX platforms that provide SO_NOSIGPIPE, OpenCloud enables it on the connected socket. On POSIX platforms without that socket option (including Linux), the TLS transport installs SIG_IGN for SIGPIPE once before establishing its first TLS channel. This is process-wide signal behavior; applications embedding the transport library must account for SIGPIPE being ignored after TLS initialization. TLS write and shutdown failures are returned through the transport result instead of terminating the process.


### Peer roles

Newly approved peers default to the `worker` role. Inspect and change local coordinator policy with:

```sh
./build/opencloud cluster list --trust ./cluster-trust.db
./build/opencloud cluster role --trust ./cluster-trust.db --id worker-a --role observer
./build/opencloud cluster role --trust ./cluster-trust.db --id worker-a --role worker
```

The current permission table allows workers to send only their own JOIN, HEARTBEAT, LEAVE, and INVENTORY messages. Observers and operators have no inbound cluster-message permissions yet. Role changes are local trust-registry edits; stop the coordinator before changing its trust file. No role currently grants remote workload-control permissions.
