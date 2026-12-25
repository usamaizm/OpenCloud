# OpenCloud

**A lightweight, open-source infrastructure platform for heterogeneous computing environments.**

OpenCloud aims to make cloud infrastructure as approachable as running a local application: deploy it on one machine, then connect more machines and execution environments into a coordinated platform.

> **Project status:** Early implementation / foundation stage. The repository now contains a C17 local node core, file-based non-secret configuration, basic host resource discovery, and a foreground heartbeat loop. It is not yet a remote cluster agent or production daemon. Workload orchestration, secure node enrollment, hypervisor integration, and bare-metal boot support are not implemented. OpenCloud is not production-ready.

## Vision

OpenCloud is the Ollama-like experience for cloud infrastructure: a simple way to turn available computing resources into an environment for running and managing workloads.

OpenCloud is intended to run directly on bare-metal hardware, as a native OS service, inside a VM, as a containerized service or agent, as a hypervisor appliance, and on suitable embedded/edge devices. These are deployment goals with different support and privilege requirements, not claims of current universal support.

## Implementation

The initial implementation uses **C17**, **CMake**, and **CTest**. GCC and Clang are initial compiler targets; MSVC compatibility is planned. Hosted execution is the first profile; freestanding bare-metal requires separate startup, memory, driver, and recovery work.

### Local node and agent

- Persistent operator configuration: node ID, display name, heartbeat interval.
- Basic resource inventory: OS, architecture, compiler, logical CPU count, and physical memory where the host API supports it.
- Explicit in-process node lifecycle.
- Foreground agent loop with periodic local heartbeat output and Ctrl+C/termination handling.

The node ID is a human-assigned label, not a cryptographic identity. Configuration contains no secrets and the application does not yet enforce file permissions. Store config files in a directory restricted to the service/operator account. The agent heartbeat is local console output; it does not communicate over a network.

## Build

Requirements: CMake 3.16+ and a C17-capable compiler.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run

Create a node configuration:

```sh
./build/opencloud node init --config ./opencloud.conf --id server-01 --name "Server 01"
```

Inspect the persisted configuration and discovered resources:

```sh
./build/opencloud node info --config ./opencloud.conf
```

Run the foreground node agent:

```sh
./build/opencloud agent run --config ./opencloud.conf
```

Press Ctrl+C to stop it. A heartbeat is emitted immediately and then at the configured interval (default 30 seconds).

## Architecture and status

The design separates the portable core, platform discovery, node agent, control plane, and workload adapters. The current agent does not yet have a network protocol, service installer, workload backend, secure enrollment, or remote control plane.

See [ARCHITECTURE.md](ARCHITECTURE.md), [DEPLOYMENT_MODEL.md](DEPLOYMENT_MODEL.md), [docs/NODE_CORE.md](docs/NODE_CORE.md), and [docs/AGENT.md](docs/AGENT.md).

## Roadmap

- [x] C17 core, CMake build, and CTest.
- [x] Node configuration validation and lifecycle.
- [x] Persist non-secret node configuration.
- [x] Report CPU count and physical memory where supported.
- [x] Foreground heartbeat agent and graceful signal handling.
- [ ] Atomic config updates and enforced secure file permissions.
- [ ] Stable machine identity and secure credential storage.
- [ ] Structured logs, service installation, and restart policy.
- [ ] Authenticated node enrollment and remote reporting.
- [ ] Workload execution, cluster coordination, and scheduling.
- [ ] Hypervisor, container, and bare-metal adapters.

See [ROADMAP.md](ROADMAP.md). Checkboxes represent implementation state, not platform-wide production support.

## Ecosystem

OpenCloud must stand on its own. Future integrations with OpenOS, FreeOS, AIOS, AIDB, AIID, AGI, and OpenC are optional and not implied to exist.

## Contributing and security

See [CONTRIBUTING.md](CONTRIBUTING.md) and [SECURITY.md](SECURITY.md). Do not expose experimental deployments to untrusted networks.

## License

Apache License 2.0. See [LICENSE](LICENSE).
