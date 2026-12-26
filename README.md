# OpenCloud

**A lightweight, open-source infrastructure platform for heterogeneous computing environments.**

OpenCloud aims to make cloud infrastructure as approachable as running a local application: deploy it on one machine, then connect more machines and execution environments into a coordinated platform.

> **Project status:** Early implementation. The repository contains a C17 local node core, authenticated multi-peer coordinator/agent networking, inventory persistence, and an initial versioned workload specification, POSIX and native Windows local process backends, and a bounded in-memory workload lifecycle manager. The native Windows workload process backend and its dedicated MSVC integration test pass in CI. The Windows named-pipe supervisor and durable state implementation pass the MSVC CI integration test. The native Windows Service wrapper and SCM lifecycle integration test pass the MSVC CI matrix; persistent desired-state storage, automatic reconciliation, remote workload control, scheduling, strong workload isolation, hypervisor integration, and bare-metal boot support are not implemented. OpenCloud is not production-ready.

## Vision

OpenCloud is the Ollama-like experience for cloud infrastructure: a simple way to turn available computing resources into an environment for running and managing workloads.

OpenCloud is intended to run directly on bare-metal hardware, as a native OS service, inside a VM, as a containerized service or agent, as a hypervisor appliance, and on suitable embedded/edge devices. These are deployment goals with different privilege requirements, not claims of current universal support.

## Implementation

The initial implementation uses **C17**, **CMake**, **CTest**, and **OpenSSL 1.1.1+** for Ed25519 identities and TLS 1.3 transport. GCC, Clang, and MSVC are CI targets. Hosted execution is the first profile; freestanding bare-metal requires separate startup, memory, driver, and recovery work.

### Local node and agent

- Persistent operator configuration: node ID, display name, heartbeat interval.
- Basic resource inventory: OS, architecture, compiler, logical CPU count, and physical memory where supported.
- Explicit in-process node lifecycle.
- Foreground agent loop with periodic local heartbeat output and Ctrl+C/termination handling.

### Cryptographic identity

- Generate a per-node Ed25519 private key and self-signed X.509 certificate.
- Validate that the private key matches its certificate.
- Display a SHA-256 certificate fingerprint for out-of-band verification.
- Refuse to overwrite an existing private key.

The private key is unencrypted PEM. On POSIX it is created with mode 0600; on Windows, secure the identity directory with a restrictive NTFS ACL yourself. The identity directory must be protected before provisioning. The TLS channel authenticates both certificates and checks an independently provisioned SHA-256 fingerprint. It wraps an already-connected socket; OpenCloud does not yet create listeners/connections, enroll peers, or authorize remote operations. A self-signed certificate is not trusted until its fingerprint/certificate is independently pinned.

## Build

Requirements: CMake 3.16+, a C17-capable compiler, and OpenSSL 1.1.1+ development files.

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

Inspect the node:

```sh
./build/opencloud node info --config ./opencloud.conf
```

Run the local foreground agent:

```sh
./build/opencloud agent run --config ./opencloud.conf
```

Provision a cryptographic identity in a protected directory:

```sh
mkdir -p ./node-identity
chmod 700 ./node-identity
./build/opencloud identity init --dir ./node-identity --id server-01
./build/opencloud identity fingerprint --dir ./node-identity
```

Share only `node-cert.pem` and its independently verified fingerprint. Never share `node-key.pem`.

## Architecture and status

The design separates the portable core, platform discovery, node agent, control plane, and workload adapters. The current agent heartbeat is local console output; it is not network communication.

See [ARCHITECTURE.md](ARCHITECTURE.md), [DEPLOYMENT_MODEL.md](DEPLOYMENT_MODEL.md), [docs/NODE_CORE.md](docs/NODE_CORE.md), [docs/AGENT.md](docs/AGENT.md), [docs/SECURE_IDENTITY.md](docs/SECURE_IDENTITY.md), and [docs/NODE_TRANSPORT.md](docs/NODE_TRANSPORT.md), and [docs/CLUSTER_SESSION_SECURITY.md](docs/CLUSTER_SESSION_SECURITY.md).

## Roadmap

See [ROADMAP.md](ROADMAP.md). In particular, automated enrollment, role-based authorization, rotation/revocation, replay protection, and production-grade service lifecycle remain unfinished.

## Contributing and security

See [CONTRIBUTING.md](CONTRIBUTING.md) and [SECURITY.md](SECURITY.md). Do not expose experimental deployments to untrusted networks.

## License

Apache License 2.0. See [LICENSE](LICENSE).


### Initial cluster membership core

The library defines approved-peer JOIN, HEARTBEAT, LEAVE, and INVENTORY messages plus lease-based stale detection. Applying messages requires the TLS-authenticated peer fingerprint, not merely a fingerprint claimed in the payload. Approved identities persist in a local trust file; inventory snapshots persist separately, while live membership state is rebuilt when nodes reconnect. See [Node Transport](docs/NODE_TRANSPORT.md).


### Running a first two-node cluster (development)

OpenCloud includes a multi-peer coordinator and reconnecting agents. The coordinator authenticates workers using a PEM bundle of approved certificates, dispatches up to 64 peer sessions concurrently, monitors heartbeat leases, and persists validated inventory snapshots. See [Node Transport](docs/NODE_TRANSPORT.md) and the [cluster session security design](docs/CLUSTER_SESSION_SECURITY.md). The security design documents the challenge-bound session envelope and least-privilege peer roles implemented in the current branch; cross-platform CI validation is pending. A POSIX integration test exercises two simultaneous worker sessions and verifies inventory persistence. The cluster transport now binds JOIN, HEARTBEAT, LEAVE, and INVENTORY frames to a fresh per-TLS-session challenge and strict sequence numbers. The local OCLDTRUST2 registry supports worker, observer, and operator roles; only workers may send their own membership and inventory messages, while observer/operator network permissions remain disabled. These changes are awaiting full cross-platform CI validation. Inspect and assign local peer roles with `opencloud cluster list --trust FILE` and `opencloud cluster role --trust FILE --id NODE_ID --role worker|observer|operator`. This remains a development control plane without automatic enrollment, coordinator failover, or remote workload control.


### Initial local workload execution

Version-1 workload specifications validate absolute executable paths and argument vectors. The POSIX backend launches directly with `execve` (no shell), supports basic CPU-time and virtual-address-space limits, and exposes poll/stop lifecycle calls. A native Windows backend launches directly with `CreateProcessW`, applies Job Object process-time/memory limits, restricts inherited handles, captures output, and terminates process trees; a Windows-specific CTest covers launch, output capture, limits, and stop. This is not a sandbox: workloads inherit the OpenCloud process's OS permissions and standard streams. A bounded manager supports submit/start/stop/inspect/refresh/delete, reclaiming slots when accepted or terminal records are deleted. POSIX and Windows foreground supervisors provide submit/start/stop/inspect/logs/list/delete commands over a local Unix-domain socket or a restricted local named pipe, respectively. On POSIX, the socket and durable state are restricted to the supervisor OS user; on Windows, the named pipe and state file are restricted to the supervisor account, SYSTEM, and local Administrators. The supervisor serializes lifecycle operations, drains combined stdout/stderr into a 4 KiB per-workload log, and atomically persists metadata using an explicit little-endian, fixed-width version-2 disk format. On supervisor restart, formerly running workloads are marked failed rather than signaling stale PIDs. The Windows supervisor now has a local named-pipe endpoint, supervisor-account/SYSTEM/Administrators access controls, per-state-path locking, and version-2 durable metadata; its MSVC integration test passes. The native Windows Service wrapper installs and runs the supervisor as LocalService, handles SCM stop/shutdown, configures restart recovery, and passes its SCM lifecycle integration test on the Windows MSVC CI runner. The POSIX supervisor supports Unix-domain socket IPC. A macOS runner exposed EPERM when signaling a workload process group, so the POSIX stop path falls back to signaling the child directly when group signaling is denied. The supervisor shutdown test now uses the portable `/bin/sleep` path; Ubuntu GCC/Clang and macOS Clang pass on the latest tested revision. Windows named-pipe supervisor and SCM service lifecycle tests pass on Windows MSVC CI. See [Workload Execution](docs/WORKLOADS.md). A Linux systemd example unit is provided at [packaging/systemd/opencloud-workload-supervisor.service](packaging/systemd/opencloud-workload-supervisor.service); it is a deployment example, not a claim of production readiness.


### Initial desired-state model

The C17 core defines a version-1 desired workload declaration with an explicit generation, target node, desired RUNNING/STOPPED state, and validated workload specification. A pure evaluator compares that declaration with an observed local workload record and reports a plan (create/start, start, stop, replace/start, no-op, or not-targeted). Evaluation is dry-run only: it does not submit, start, stop, delete, persist, schedule, or send remote commands. See [Desired State and Reconciliation](docs/DESIRED_STATE.md).
