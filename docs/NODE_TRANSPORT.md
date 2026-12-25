# Mutual-TLS Node Transport and Protocol

**Status:** The repository now provides a blocking TCP socket helper, a TLS 1.3 mutual-authentication channel, and a bounded version-1 message framing layer. A POSIX integration test connects two local TLS peers and exchanges a framed message. The cluster membership state machine is a separate library component with unit coverage.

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

The `opencloud_tls_channel_accept()` and `opencloud_tls_channel_connect()` functions wrap an already-connected TCP socket. Both sides present their own certificate and private key, load the other side's certificate as a trust anchor, require peer authentication, and compare the presented certificate's SHA-256 fingerprint against the operator-provided pin. TLS 1.3 is required.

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

On POSIX systems, CTest runs `opencloud_transport_tests`, which creates two independent identities, connects a local TCP client to a loopback listener, completes mutual TLS authentication, and exchanges a framed message. The Windows CI job builds the portable TCP layer; the socketpair integration test is currently POSIX-only.

## Remaining limitations

- No CLI cluster server/client commands or long-running listener service.
- No protocol message catalogue, version negotiation, request correlation, or application authorization.
- No automatic enrollment, certificate rotation, revocation, or trust-store management.
- No nonblocking I/O, deadlines, rate limiting, backpressure, reconnect strategy, or audit logging.
- No running network dispatcher or remote heartbeat service; the membership state machine and message encoders are library primitives only.
- No remote inventory persistence or workload control messages.
- A TLS-authenticated peer is not automatically authorized to perform administrative actions.

Do not expose remote management until enrollment, authorization, message semantics, rate limits, audit logging, and lifecycle behavior are implemented and reviewed.


## Cluster membership protocol (initial core)

The cluster core defines three version-1 message types: JOIN (0x0101), HEARTBEAT (0x0102), and LEAVE (0x0103). Each carries a fixed 160-byte payload: a 64-byte NUL-padded node ID followed by a 96-byte NUL-padded certificate fingerprint. This avoids dynamic allocation and gives deterministic payload bounds.

A coordinator must approve a node ID and its fingerprint locally before JOIN is accepted. Applying a message also requires the caller to supply the fingerprint pinned during the TLS handshake; the payload fingerprint must match both that authenticated channel fingerprint and the coordinator's approved record. This prevents an authenticated peer from claiming another approved node's identity in the message body.

JOIN marks the approved peer ONLINE. HEARTBEAT refreshes its last-seen monotonic timestamp and can revive a STALE peer. LEAVE marks it OFFLINE. The caller periodically invokes `opencloud_cluster_expire()` with a monotonic clock value and heartbeat lease; peers beyond the lease become STALE. Use a monotonic clock, not wall-clock time.

The live membership and inventory state is an in-memory fixed-capacity table (64 peers); it is not persisted, replicated, or protected by internal locks. Approved node IDs and certificate fingerprints can be persisted separately through the strict trust-registry file API. The service currently loads that trust file at startup and handles one configured peer per process. The application must serialize access, derive the authenticated fingerprint from the TLS connection configuration, and schedule expiration. The message helpers do not themselves run a network service or dispatch messages. There is no quorum, leader election, coordinator failover, or replay protection yet.


## Running the initial coordinator/agent service

The first runnable service supports one configured remote peer per coordinator process. The persistent trust registry can hold 64 approvals, but the TLS listener is deliberately pinned to a single peer certificate per process because the current TLS accept API takes one peer pin at handshake time.

On the coordinator, create its identity, exchange certificates and fingerprints out-of-band, then approve the remote node:

```sh
opencloud identity init --dir ./coordinator-identity --id coordinator
opencloud cluster approve --trust ./cluster-trust.db --id worker-1 --fingerprint '<worker SHA-256 fingerprint>'
opencloud cluster serve --trust ./cluster-trust.db --identity-dir ./coordinator-identity --peer-id worker-1 --peer-cert ./worker-identity/node-cert.pem --peer-fingerprint '<worker SHA-256 fingerprint>' --bind 127.0.0.1 --port 7443
```

On the worker, trust the coordinator's public certificate and connect:

```sh
opencloud identity init --dir ./worker-identity --id worker-1
opencloud cluster join --identity-dir ./worker-identity --id worker-1 --host 127.0.0.1 --port 7443 --coordinator-cert ./coordinator-identity/node-cert.pem --coordinator-fingerprint '<coordinator SHA-256 fingerprint>' --interval 15
```

The trust registry is a strict node-id=fingerprint text file. It is written through a temporary file and owner-only permissions on POSIX. On Windows, the current CRT permission mode is not a substitute for a restrictive NTFS ACL; secure the containing directory and file ACLs explicitly. Approval must be performed locally by an operator. The agent sends JOIN, a one-time INVENTORY report (OS, architecture, logical CPU count, and physical memory), periodic HEARTBEAT, and LEAVE on clean shutdown. The coordinator validates the TLS certificate pin and then independently checks that the message identity matches the approved registry entry before retaining the inventory in its in-memory peer record.

The coordinator defaults to binding 127.0.0.1; use --bind with an explicit interface address to expose it beyond loopback. Inventory uses a fixed 300-byte version-1 payload. The single-peer example above is superseded by the multi-peer coordinator section below; use the new trust-bundle command when operating more than one worker.


## Multi-peer coordinator and inventory snapshots

The coordinator now serves multiple approved workers in one process. Build a PEM trust bundle containing the public certificate for every approved worker (one PEM certificate per node). The trust registry and certificate bundle must describe the same identities:

\`\`\`sh
cat ./worker-a/node-cert.pem ./worker-b/node-cert.pem > ./peer-bundle.pem
chmod 600 ./peer-bundle.pem

opencloud cluster approve --trust ./cluster-trust.db --id worker-a --fingerprint '<worker-a SHA-256 fingerprint>'
opencloud cluster approve --trust ./cluster-trust.db --id worker-b --fingerprint '<worker-b SHA-256 fingerprint>'

opencloud cluster serve --trust ./cluster-trust.db --trust-bundle ./peer-bundle.pem --inventory ./inventory.db --identity-dir ./coordinator-identity --bind 127.0.0.1 --port 7443 --timeout 90
\`\`\`

Each worker uses the same coordinator certificate/fingerprint and its own node identity:

\`\`\`sh
opencloud cluster join --identity-dir ./worker-a --id worker-a --host 127.0.0.1 --port 7443 --coordinator-cert ./coordinator-identity/node-cert.pem --coordinator-fingerprint '<coordinator fingerprint>' --interval 15
\`\`\`

Repeat the join command for each approved worker. The coordinator authenticates the TLS client against the PEM bundle, obtains the certificate fingerprint from the completed handshake, and maps that fingerprint to the locally approved node ID. The message's node ID and fingerprint must still match this authenticated identity. Each node may have one active session; up to 64 peers are handled concurrently by a bounded thread-per-peer dispatcher. The coordinator expires leases from its accept loop, so idle peer threads do not own membership timing.

Inventory snapshots are stored separately from the trust registry in a strict text file. They are atomically replaced and owner-only on POSIX; Windows operators must secure the containing directory and NTFS ACLs. The coordinator restores inventory only when the saved node ID and fingerprint still match an approved identity. Live ONLINE/STALE state is intentionally not restored after restart; peers must reconnect and JOIN again.

The agent reconnects after transport failure using exponential backoff capped at 30 seconds. A coordinator shutdown interrupts active peer sockets so worker threads can exit. TLS handshakes are bounded by a short socket timeout; established peer reads use the heartbeat lease timeout so ordinary heartbeat intervals do not cause idle disconnects.

This remains an early control-plane implementation: no nonblocking event loop, connect deadline, authorization roles, replay protection, inventory version negotiation, coordinator failover, or workload control plane. A trust bundle is a local operator-managed file; certificate enrollment and rotation are not automated.
