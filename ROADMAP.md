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
- [ ] Validate restrictive Windows ACLs for cluster trust registries and inventory snapshots across CI (current-user + LocalSystem DACL, protected ACL validation, owner checks, and reparse-point rejection are implemented; parent-directory ACL hardening remains an operator requirement).
- [ ] Identity rotation and revocation.
- [x] TLS 1.3 mutual-authentication channel primitive with pinned peer certificate fingerprints.
- [x] Blocking TCP listener/client primitives and bounded versioned message framing.
- [x] Explicitly approved peer registry with JOIN, HEARTBEAT, LEAVE, and lease-based stale detection core.
- [x] Persistent operator-approved trust registry and running concurrent network dispatcher.
- [x] Authenticated remote inventory reporting with persistent snapshots.
- [x] Offline lease expiration and agent reconnect with bounded exponential backoff.
- [x] Implement and validate per-connection cryptographic challenges, sequence-checked envelopes, and coordinator/agent reconnect behavior across the full CI matrix (Ubuntu GCC/Clang, macOS Clang, Windows MSVC passed in CI run 51913561676; replay regression test for each cluster message type passed in run 51916405071); implementation is in `src/cluster/session.c` and `src/cluster/service.c`.
- [x] Implement and validate versioned OCLDTRUST2 peer roles, legacy-to-worker trust migration, and core-level authorization enforcement across the full CI matrix (Ubuntu GCC/Clang, macOS Clang, Windows MSVC passed in CI run 51913561676); implementation is in `src/cluster/membership.c`.
- [ ] Validate strict cluster state-file ownership, ACLs, symlink/reparse-point rejection, safe parent-directory checks, and duplicate snapshot rejection across the full CI matrix.
- [ ] Privilege separation and audit events.

## Stage 3 — Workloads and adapters

- [x] Define a version-1 workload specification and validation contract.
- [x] Implement a POSIX local process backend using direct execve (no shell) with basic CPU-time/address-space limits.
- [x] Implement a native Windows `CreateProcessW` backend, Job Object process-time/memory limits, bounded output capture, and process-tree termination (MSVC CI integration test passes).
- [x] Add an in-memory bounded workload registry with submit, start, stop, inspect, refresh, and lifecycle states.
- [x] Capture combined POSIX stdout/stderr into a bounded 4 KiB in-memory record buffer.
- [x] Add a POSIX foreground supervisor, owner-only local socket, atomic durable metadata snapshots, and CLI submit/start/stop/inspect/logs/list operations.
- [x] Define an explicit little-endian, fixed-width version-2 workload metadata snapshot format independent of C structure layout.
- [x] Implement Windows named-pipe supervisor IPC and durable workload metadata storage (MSVC CI integration test passes).
- [x] Add POSIX process-group termination for stopped workloads.
- [x] Add workload deletion/reclamation for accepted and terminal records.
- [x] Add an example Linux systemd unit for the POSIX workload supervisor.
- [x] Add native Windows Service integration (SCM install/start/stop/shutdown, LocalService execution, recovery configuration, and Windows lifecycle CTest pass on MSVC CI).
- [ ] Add native OS and container runtime adapters.
- [ ] Test resource limits, failure recovery, and isolation boundaries.

## Stage 4 — Cluster and scheduling

- [x] Initial JOIN/HEARTBEAT/LEAVE membership state machine and lease-based stale detection.
- [x] Coordinator process recovery restores trusted peers and last-known inventory but resets volatile leases; workers must authenticate and JOIN again. This is not HA or multi-coordinator consensus.\n- [x] Version-1 desired workload declarations and side-effect-free local drift evaluation (dry-run API only).\n- [ ] Persist desired declarations and implement an authenticated, policy-checked reconciliation executor.
- [ ] Capability-driven placement and resource accounting.
- [ ] Scheduling constraints and affinity rules.
- [ ] Mixed-OS/architecture interoperability testing.
- [x] Worker reconnect and lease-based stale detection.
- [ ] Node-loss recovery and coordinator high availability (failover/consensus remain unimplemented).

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
- [x] POSIX mutual-TLS trust-bundle test and concurrent two-worker coordinator/agent integration test.
- [ ] Cross-platform socket/TLS handle validation and Windows integration test.
- [x] Timed accept, bounded TLS handshake/read waits, and graceful socket interruption.
- [x] Agent reconnect with bounded exponential backoff.
- [ ] Nonblocking I/O, outbound connect deadlines, cancellation tokens, and service-manager lifecycle.
- [ ] Protocol message catalogue, version negotiation, and request correlation.
- [x] Persistent operator-approved peer trust registry (owner-only POSIX file permissions; Windows ACL enforcement implemented, pending CI validation).
- [x] Concurrent coordinator dispatcher for up to 64 approved TLS peers, with JOIN/HEARTBEAT/LEAVE handling.
- [x] Multi-peer TLS trust bundle and bounded concurrent connection handling (up to 64 approved peers).
- [ ] Durable enrollment automation and network service hardening.
- [x] Operator-provisioned worker/observer/operator roles with core-level authorization checks (cross-platform CI run 51913561676).
- [x] Authenticated periodic node inventory reporting (OS, architecture, CPU count, physical memory) retained in coordinator memory and persisted as snapshots.
- [x] Persistent inventory snapshots validated against approved node identities.
- [x] Periodic inventory refresh (every five heartbeats, capped at one hour).
- [ ] Resource-delta reporting.
