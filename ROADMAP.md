# OpenCloud Roadmap

This roadmap is staged around portable foundations. A checkbox means work is complete only when code, tests, and documentation support the claim.

## Stage 0 — Architecture and C foundation

- [x] Establish project identity and initial design principles.
- [x] Record the initial control-plane and node architecture.
- [x] Establish deployment-environment agnostic as a core principle.
- [x] Select C17 as the initial implementation language baseline.
- [x] Add a CMake-based starter executable and CTest smoke/unit tests.
- [x] Define initial node configuration and lifecycle API.
- [x] Add initial OS, architecture, compiler, and logical CPU reporting.
- [ ] Define the versioned node capability schema and adapter contract.
- [ ] Define the first supported OS/CPU matrix and threat model.
- [ ] Validate CI builds for the first compiler/platform matrix.

## Stage 1 — First native node

**Goal:** OpenCloud runs as a local node process on a tested OS.

- [x] Provide a minimal executable with help and version output.
- [x] Provide in-process node initialization, start, and stop transitions.
- [x] Report operator-configurable node ID and basic host capabilities.
- [ ] Persist node configuration and identity safely.
- [ ] Collect memory, storage, device, and network capabilities.
- [ ] Select and validate the first supported OS and CPU architecture target.
- [ ] Implement structured logging and graceful process shutdown.
- [ ] Add periodic health reporting and a real node service.
- [ ] Add native service installation and lifecycle integration.

## Stage 2 — Portable build and packaging

**Goal:** build and distribute supported targets reproducibly.

- [x] Establish C17 and CMake as the initial build baseline.
- [ ] Validate GCC and Clang builds on supported targets.
- [ ] Add MSVC build validation.
- [ ] Add cross-compilation toolchains and architecture test strategy.
- [ ] Build reproducible native packages for the first supported OS.
- [ ] Publish a container image for supported roles.
- [ ] Document container privileges, mounts, namespaces, and limitations.
- [ ] Define a VM appliance packaging approach.

## Stage 3 — Local workloads and adapters

- [ ] Define versioned workload and capability schemas.
- [ ] Implement the first workload backend.
- [ ] Add inspect, start, stop, and logs.
- [ ] Add a native OS adapter.
- [ ] Add a container runtime adapter.
- [ ] Test backend failure and restart behavior.

## Stage 4 — Secure distributed nodes

- [ ] Define node identity, enrollment, rotation, and revocation.
- [ ] Authenticate and encrypt control communication.
- [ ] Add remote node health and capability inventory.
- [ ] Define safe disconnected-agent behavior.
- [ ] Review privileged operation boundaries.

## Stage 5 — First cluster and heterogeneous scheduling

- [ ] Add cluster membership and desired-state reconciliation.
- [ ] Implement capability-driven placement.
- [ ] Add basic scheduling constraints and resource accounting.
- [ ] Test mixed supported OS and architecture nodes.
- [ ] Test node loss, reconnect, and coordinator restart.

## Stage 6 — Infrastructure backends

- [ ] Add a hypervisor adapter and VM lifecycle management.
- [ ] Design bare-metal provisioning and recovery.
- [ ] Add edge/embedded agent profiles where resources permit.
- [ ] Define storage and networking extension contracts.
- [ ] Add additional OS and architecture targets based on tested demand.
- [ ] Define a separate freestanding/bare-metal runtime profile if justified.

## Stage 7 — Operator experience and ecosystem

- [ ] Stabilize public APIs and adapter compatibility rules.
- [ ] Improve CLI and diagnostics.
- [ ] Build a dashboard on the public API.
- [ ] Publish SDKs and integration guidance.
- [ ] Develop optional ecosystem adapters.

## Release discipline

Do not claim universal platform support because the code compiles. Publish a tested support matrix, known limitations, security assumptions, upgrade and recovery guidance, and test results for each supported deployment mode.
