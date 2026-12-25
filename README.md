# OpenCloud

**A lightweight, open-source infrastructure platform for heterogeneous computing environments.**

OpenCloud aims to make cloud infrastructure as approachable as running a local application: deploy it on one machine, then connect more machines and execution environments into a coordinated platform.

> **Project status:** Early implementation / foundation stage. The current code includes a C17 local node core with configuration validation, in-process lifecycle transitions, and basic platform capability reporting. It is not yet a daemon or distributed cluster. Workload orchestration, hypervisor integration, persistent identity, and bare-metal boot support are not implemented. OpenCloud is not production-ready.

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

## Implementation

The initial implementation uses **C17** with **CMake** and **CTest**.

- C17 is the language baseline; C23 may be evaluated later.
- GCC and Clang are initial compiler targets; MSVC compatibility is planned.
- The portable core is kept separate from platform-specific code.
- The initial core has no third-party runtime dependencies.
- Hosted native execution is the first profile. Freestanding bare-metal support requires a separate runtime, startup, memory, driver, and recovery design.

### Local node core

The node API validates a small configuration, initializes node state, exposes explicit start/stop transitions, and reports compile-time OS/architecture/compiler plus logical CPU count where available. Memory capacity is deliberately reported as unknown until platform-specific collection is implemented.

The default `local-node` ID is a development placeholder, not a secure or globally unique identity. Node configuration is currently in memory and is not persisted.

## Build from source

Requirements: CMake 3.16 or newer and a C17-capable compiler (GCC or Clang).

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Run the executable:

```sh
./build/opencloud --help
./build/opencloud --version
./build/opencloud status
./build/opencloud node info --id rack-a-node-01
```

On Windows, run the generated `opencloud.exe` from the selected CMake build directory.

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

See [ARCHITECTURE.md](ARCHITECTURE.md), [DEPLOYMENT_MODEL.md](DEPLOYMENT_MODEL.md), and [docs/NODE_CORE.md](docs/NODE_CORE.md).

## Roadmap

- [x] C17 starter, CMake build, and initial tests.
- [x] Local node configuration validation and lifecycle API.
- [x] Initial OS, architecture, compiler, and logical CPU reporting.
- [ ] Persist node configuration and identity safely.
- [ ] Collect memory and additional hardware capabilities.
- [ ] Add structured logging, graceful process lifecycle, and native service integration.
- [ ] Define secure node enrollment and remote management.
- [ ] Introduce cluster coordination and capability-driven scheduling.
- [ ] Add workload, hypervisor, VM, and bare-metal provisioning adapters.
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
