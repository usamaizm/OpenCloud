# OpenCloud Roadmap

This roadmap is intentionally staged. Each milestone should produce a testable, useful result. A checkbox means work is complete only after code, tests, and documentation support the claim.

## Stage 0 — Foundation

- [x] Establish project identity and initial design principles.
- [x] Record a first conceptual architecture.
- [ ] Review architecture and threat-model assumptions.
- [ ] Select and document the first implementation scope.
- [ ] Add CI, formatting, linting, and test conventions.

## Stage 1 — Local foundation

**Goal:** OpenCloud can run as a local service and report its own state.

- [ ] Create the initial Go module and command entry point.
- [ ] Define versioned configuration and validation.
- [ ] Implement `opencloud version` and `opencloud status`.
- [ ] Add structured logging and graceful shutdown.
- [ ] Persist minimal local metadata.
- [ ] Add unit and integration tests.

## Stage 2 — Local workloads

**Goal:** manage a workload on one machine through a stable API.

- [ ] Define a minimal workload specification.
- [ ] Prototype and select the first workload runtime.
- [ ] Implement inspect, start, stop, and logs.
- [ ] Report observed state and actionable errors.
- [ ] Document data and secret handling.

## Stage 3 — Secure node model

**Goal:** make machine identity and remote control safe enough to prototype.

- [ ] Define node identity and enrollment.
- [ ] Implement authenticated control communication.
- [ ] Add credential rotation and revocation.
- [ ] Define behavior during disconnection.
- [ ] Write and review a threat model.

## Stage 4 — First cluster

**Goal:** coordinate workloads across a small number of machines.

- [ ] Implement node registration and health reporting.
- [ ] Maintain a cluster resource inventory.
- [ ] Add basic placement and scheduling.
- [ ] Reconcile desired and observed workload state.
- [ ] Test node loss, reconnect, and coordinator restart.

## Stage 5 — Storage and networking

- [ ] Define storage lifecycle and ownership.
- [ ] Add a documented local volume implementation.
- [ ] Define service discovery and endpoint behavior.
- [ ] Evaluate CNI-compatible networking.
- [ ] Prototype distributed storage only against demonstrated requirements.

## Stage 6 — Operator experience and ecosystem

- [ ] Stabilize and version the public API.
- [ ] Improve CLI workflows and diagnostics.
- [ ] Build a dashboard on the public API.
- [ ] Publish SDKs and integration guidance.
- [ ] Develop optional ecosystem adapters.

## Release discipline

Do not label a milestone production-ready solely because its happy path works. Require documented limitations, automated tests, security review appropriate to the scope, upgrade/backup guidance, and tested failure behavior.
