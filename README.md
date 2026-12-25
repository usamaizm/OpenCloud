# OpenCloud

**A lightweight, open-source infrastructure platform for heterogeneous computing environments.**

OpenCloud aims to make cloud infrastructure as approachable as running a local application: deploy it on one machine, then connect more machines and execution environments into a coordinated platform.

> **Project status:** Early foundation / design stage. The architecture and roadmap describe intended direction, not completed functionality. OpenCloud is not yet production-ready.

## Vision

OpenCloud is the Ollama-like experience for cloud infrastructure: a simple way to turn available computing resources into an environment for running and managing workloads.

OpenCloud is intended to run:
- Directly on bare-metal hardware.
- As a native service on an existing operating system.
- Inside a virtual machine.
- As a containerized service or agent.
- As an appliance on supported hypervisors.
- On suitable embedded and edge devices.

It should also be able to manage workloads across different backends, subject to each node's capabilities and permissions. The environment OpenCloud runs on is distinct from the workloads it manages.

## Design principles

1. **Deployment agnostic:** separate core behavior from OS, hypervisor, and runtime specifics.
2. **Local-first:** one machine is a useful starting point; a cluster is an extension.
3. **Capability-driven:** schedule workloads according to what nodes can actually do.
4. **Lightweight by default:** keep the core small; add adapters when justified.
5. **Open and portable:** avoid mandatory dependence on one vendor or cloud provider.
6. **Secure by design:** explicit identities, least privilege, and safe defaults.
7. **Observable and recoverable:** make state, failures, and recovery understandable.
8. **Independent core:** integrations with other projects are optional.
9. **Honest status:** distinguish implemented, experimental, planned, and aspirational features.

## Architecture

The design separates:
- **Control plane:** API, identity, policy, desired state, reconciliation, and scheduling.
- **Node agent:** platform-aware resource discovery and authorized local operations.
- **Platform adapters:** native OS, container, hypervisor, and bare-metal integrations.
- **Workload backends:** execution and lifecycle management for supported workload types.
- **Operator interfaces:** CLI, dashboard, and APIs.

See [ARCHITECTURE.md](ARCHITECTURE.md) and [DEPLOYMENT_MODEL.md](DEPLOYMENT_MODEL.md).

## Roadmap

- [ ] Define the portable node, capability, and adapter contracts.
- [ ] Select the first OS and CPU architecture support target.
- [ ] Build a minimal native node service and CLI.
- [ ] Package the supported service as a container.
- [ ] Add local workload lifecycle management.
- [ ] Add secure node enrollment and remote management.
- [ ] Introduce cluster coordination and capability-driven scheduling.
- [ ] Add hypervisor, VM, and bare-metal provisioning adapters.
- [ ] Expand OS, architecture, edge, storage, and networking support.

See [ROADMAP.md](ROADMAP.md). Items are goals, not claims of existing functionality.

## Ecosystem

OpenCloud must stand on its own. Future optional integrations may connect it with OpenOS, FreeOS, AIOS, AIDB, AIID, AGI, and OpenC. No integration is implied to exist today.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Security

See [SECURITY.md](SECURITY.md). Do not expose experimental deployments or management interfaces to untrusted networks.

## License

Apache License 2.0. See [LICENSE](LICENSE).
