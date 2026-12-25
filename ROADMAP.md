# OpenCloud Roadmap

This roadmap is staged around portable foundations. A checkbox means work is complete only when code, tests, and documentation support the claim.

## Stage 0 — Architecture foundation

- [x] Establish project identity and initial design principles.
- [x] Record the initial control-plane and node architecture.
- [x] Establish deployment-environment agnostic as a core principle.
- [ ] Define node capability schema and adapter contract.
- [ ] Define the first support matrix and threat model.

## Stage 1 — First native node

**Goal:** OpenCloud runs as a local service on one supported OS.

- [ ] Choose first OS and CPU architecture target.
- [ ] Create Go module, CLI, and node service.
- [ ] Implement configuration, version, status, logging, and graceful shutdown.
- [ ] Report node identity, platform, health, and basic capabilities.
- [ ] Persist minimal local metadata and test recovery.

## Stage 2 — Portable packaging

**Goal:** provide multiple installation forms without changing core semantics.

- [ ] Build reproducible native packages for the first OS.
- [ ] Publish a container image for supported roles.
- [ ] Document container privileges, mounts, namespaces, and limitations.
- [ ] Define a VM appliance packaging approach.
- [ ] Establish cross-compilation and architecture test strategy.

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

## Stage 7 — Operator experience and ecosystem

- [ ] Stabilize public APIs and adapter compatibility rules.
- [ ] Improve CLI and diagnostics.
- [ ] Build a dashboard on the public API.
- [ ] Publish SDKs and integration guidance.
- [ ] Develop optional ecosystem adapters.

## Release discipline

Do not claim universal platform support because the code compiles. Publish a tested support matrix, known limitations, security assumptions, upgrade and recovery guidance, and test results for each supported deployment mode.
