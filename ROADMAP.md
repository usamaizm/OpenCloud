# OpenCloud Roadmap

A checkbox is complete only when code and tests support the claim. Platform support is claimed only after CI or documented manual validation.

## Stage 0 — C foundation

- [x] C17 baseline, CMake build, and CTest.
- [x] Portable node configuration and lifecycle API.
- [x] Basic OS, architecture, compiler, and CPU discovery.
- [x] File-based persistence for non-secret node configuration.
- [x] Physical memory discovery where supported by host APIs.
- [x] Foreground local agent heartbeat loop with signal-based shutdown.
- [ ] Atomic configuration writes and platform-enforced file permissions.
- [ ] Versioned capability schema and adapter contract.
- [ ] Threat model and first supported platform matrix.

## Stage 1 — Reliable native node

- [x] Ed25519 node keypair and self-signed X.509 certificate provisioning.
- [x] SHA-256 certificate fingerprint and key/certificate consistency check.
- [ ] OS-enforced private-key ACLs on all supported platforms and encrypted/keychain-backed storage.
- [ ] Configuration directory discovery and service-account permissions.
- [ ] Structured logging, log levels, and diagnostic output.
- [ ] Service installation, startup, restart policy, and graceful shutdown.
- [ ] Resource discovery for storage, network interfaces, devices, and accelerators.
- [ ] Capability schema with explicit unknown/unavailable states.
- [ ] Health reporting and local diagnostics.

## Stage 2 — Secure distributed agent

- [ ] Automated peer enrollment and trust-store management; current trust is operator-provisioned by certificate and fingerprint.
- [ ] Identity rotation and revocation.
- [x] TLS 1.3 mutual-authentication channel primitive with pinned peer certificate fingerprints.
- [x] Blocking TCP listener/client primitives and bounded versioned message framing.
- [x] Explicitly approved peer registry with JOIN, HEARTBEAT, LEAVE, and lease-based stale detection core.
- [ ] Persistent trust store and running network message dispatcher.
- [ ] Remote inventory reporting.
- [ ] Offline behavior, retry/backoff, and replay protection.
- [ ] Privilege separation and audit events.

## Stage 3 — Workloads and adapters

- [ ] Define versioned workload specifications and lifecycle contract.
- [ ] Implement the first local workload backend.
- [ ] Add inspect, start, stop, restart, and logs.
- [ ] Add native OS and container runtime adapters.
- [ ] Test resource limits, failure recovery, and isolation boundaries.

## Stage 4 — Cluster and scheduling

- [x] Initial JOIN/HEARTBEAT/LEAVE membership state machine and lease-based stale detection.
- [ ] Persistent live membership state, desired-state reconciliation, coordinator recovery, and replay protection.
- [ ] Capability-driven placement and resource accounting.
- [ ] Scheduling constraints and affinity rules.
- [ ] Mixed-OS/architecture interoperability testing.
- [ ] Node loss, reconnect, and coordinator recovery.

## Stage 5 — Infrastructure backends

- [ ] Hypervisor adapter and VM lifecycle.
- [ ] Bare-metal provisioning, boot, and recovery design.
- [ ] Edge/embedded profiles.
- [ ] Storage and networking extension contracts.
- [ ] Expand OS and architecture matrix based on tested demand.

## Stage 6 — Operator experience

- [ ] Stable API, CLI, and adapter compatibility policy.
- [ ] Dashboard and SDKs.
- [ ] Reproducible packages and container images for tested targets.
- [ ] Optional ecosystem integrations.

## Release discipline

Do not claim universal platform support because the code compiles. Publish a tested support matrix, known limitations, security assumptions, upgrade and recovery guidance, and results for every supported deployment mode.


## Node-to-node networking

- [x] Blocking IPv4/IPv6 TCP listen, accept, connect, and close primitives.
- [x] Version-1 fixed-header message framing with a 1 MiB payload ceiling and caller-owned buffers.
- [x] POSIX two-peer mutual-TLS framed-message integration test.
- [ ] Cross-platform socket/TLS handle validation and Windows integration test.
- [ ] Nonblocking I/O, deadlines, cancellation, reconnect, and graceful listener lifecycle.
- [ ] Protocol message catalogue, version negotiation, and request correlation.
- [x] Persistent operator-approved peer trust registry (owner-only POSIX file permissions).
- [x] Blocking coordinator listener and agent JOIN/HEARTBEAT/LEAVE dispatcher for one configured peer.
- [ ] Multi-peer TLS trust bundle and concurrent connection handling.
- [ ] Durable enrollment automation, authorization roles, and network service hardening.
- [x] Authenticated one-time node inventory report (OS, architecture, CPU count, physical memory) retained in coordinator memory.
- [ ] Persistent resource snapshots and periodic inventory refresh.
