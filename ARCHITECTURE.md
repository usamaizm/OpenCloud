# OpenCloud Architecture

**Status:** Initial design proposal. This document records intended boundaries and open decisions; it is not a description of implemented software.

## 1. Architectural goal

OpenCloud is a portable infrastructure operating layer for managing compute and workloads across heterogeneous execution environments. It must be deployable directly on physical hardware or hosted by an existing operating system, hypervisor, virtual machine, or container platform.

The architecture separates three concerns:

1. **Deployment substrate:** where OpenCloud itself executes.
2. **OpenCloud control plane:** identity, API, desired state, policy, scheduling, and coordination.
3. **Workload backends:** how OpenCloud provisions and operates workloads on a given substrate.

Do not confuse the environment OpenCloud runs on with the environments it manages. A containerized OpenCloud control plane may manage bare-metal nodes; a bare-metal OpenCloud node may manage virtual machines and containers.

## 2. Deployment environments

The target is broad portability, subject to platform capabilities and implementation maturity.

| Environment | Intended deployment model | Important considerations |
|---|---|---|
| Bare metal | Native installation or bootable/appliance image | Hardware discovery, drivers, firmware, secure boot, recovery |
| General-purpose OS | Native service/daemon | OS-specific service manager, permissions, filesystem, networking |
| Virtual machine | Guest service or appliance image | Virtual hardware, snapshots, guest lifecycle |
| Container | Container image for supported control/agent roles | Namespaces, cgroups, capabilities, mounts, host integration |
| Hypervisor | Native management service or integration adapter | Hypervisor APIs, VM lifecycle, storage and virtual networking |
| Embedded / edge | Minimal agent where resources permit | CPU architecture, memory, storage, connectivity, cross-compilation |

“Deployable anywhere” is a portability objective, not a claim that every platform is supported today. Some environments require privileged access or platform-specific adapters. A container without host privileges cannot automatically manage its host or create arbitrary virtual machines.

## 3. Deployment profiles

Keep deployment profiles distinct from workload backends:

- **Native node:** OpenCloud runs as a service on an existing OS.
- **Containerized control plane:** control services run in containers; agents may run separately with explicitly granted host access.
- **Virtual appliance:** a prebuilt VM image boots into an OpenCloud-managed node.
- **Bare-metal appliance:** a dedicated image or installer provisions a machine to boot OpenCloud components.
- **Embedded agent:** a reduced node agent reports resources and executes only supported operations.
- **Hosted control plane:** control services manage remote nodes; this is a topology, not a requirement for cloud-provider hosting.

The first milestone should support one native OS target cleanly. Container packaging can follow. Bare-metal images and hypervisor integrations should be designed for, but implemented only after the core interfaces are stable.

## 4. Conceptual architecture

```text
             CLI / Dashboard / API clients / SDKs
                             |
                     OpenCloud API
                             |
                  Control Plane Services
          identity | desired state | policy | scheduler
                             |
                  Resource & Node Registry
                             |
               Deployment / Backend Interfaces
             /              |                 \
        Native OS       Container/VM       Hypervisor
          Agent           Adapter            Adapter
             \              |                 /
              +--------- Workload Model -----+
                             |
               Compute / Network / Storage
```

This is a logical architecture. Components may be combined into one process in a small installation and separated in larger deployments.

### Control plane

Owns the public API, configuration, identity, policy, desired state, reconciliation, and (later) scheduling. It should not contain OS-specific process, filesystem, or hypervisor logic.

### Node agent

Runs where OpenCloud needs to observe or operate resources. It reports capabilities and health, authenticates to the control plane, and invokes only authorized local operations through backend adapters. The agent should be small enough to support reduced edge deployments.

### Platform adapters

Translate OpenCloud's portable resource operations into platform-specific operations. Examples include:
- OS service/process and filesystem integration.
- Container runtime integration.
- Hypervisor and virtual-machine lifecycle integration.
- Bare-metal provisioning and hardware inventory.
- Platform-specific networking and storage.

Adapters must declare capabilities and limitations. The control plane must not assume that every node supports every operation.

### Workload backends

Provide a consistent workload lifecycle interface while retaining backend-specific features where necessary. Do not pretend that containers, virtual machines, and bare-metal workloads have identical isolation or lifecycle semantics.

## 5. Capability-based scheduling

Scheduling must be based on declared and observed capabilities, not platform labels alone.

A node may report capabilities such as:
- CPU architecture and instruction features.
- CPU and memory capacity.
- Available storage classes and capacity.
- Network features and connectivity.
- Supported workload isolation modes.
- Available runtime and hypervisor backends.
- Device access and accelerators.
- Platform and agent versions.

A workload declares requirements and constraints. The scheduler places it only where those requirements can be satisfied. Unknown capabilities should fail closed for privileged or security-sensitive operations.

## 6. Resource and workload model

- **Node:** a machine or execution host with stable identity, platform information, capabilities, health, and capacity.
- **Workload:** an application or service with desired state, requirements, and lifecycle.
- **Deployment:** a versioned workload specification and placement intent.
- **Instance:** a concrete execution of a workload on a particular backend.
- **Volume:** a data resource with explicit lifecycle, ownership, and attachment semantics.
- **Network:** a connectivity resource with declared scope and policy.
- **Service:** a stable way to address a workload endpoint.
- **Event:** an observable state transition or operational condition.

Keep logical identity separate from physical placement. A workload should remain addressable when its instance moves between compatible nodes.

## 7. Control loop

1. A user submits a validated desired state.
2. The control plane stores the desired state and records the request.
3. The scheduler selects a node based on requirements and capabilities.
4. The node agent invokes the selected backend adapter.
5. The backend reports observed state and operation results.
6. Reconciliation continues until desired and observed state converge or a clear error is reported.

Operations should be idempotent where practical. Retries must not accidentally duplicate workloads or destructive actions.

## 8. Security boundaries

- Give every node and control-plane instance a distinct identity.
- Authenticate and encrypt control-plane communication.
- Apply least privilege to users, agents, adapters, and workloads.
- Treat host-level and hypervisor-level operations as highly privileged.
- Do not expose management APIs publicly by default.
- Validate workload specifications and backend parameters.
- Keep secrets out of logs and ordinary configuration output.
- Define audit events for security-sensitive changes.
- Make trust boundaries explicit; a resource descriptor is not authorization.
- Treat partitions, stale node state, and partial failures as normal.

A threat model and credential lifecycle are required before remote cluster joins or privileged host management.

## 9. Proposed implementation direction

Initial candidates, subject to prototypes:
- Go for the core and node agent.
- A narrow, capability-advertising backend interface.
- Versioned HTTP/JSON public API initially.
- SQLite for a single-node prototype behind a persistence boundary.
- One native OS target as the first supported deployment.
- Container packaging as an early distribution target.
- Containerd or another runtime selected after a focused evaluation.
- Hypervisor and bare-metal provisioning adapters introduced incrementally.

Avoid building a generic plugin framework before two real adapters prove the interface.

## 10. Explicit non-goals for the first milestone

- Supporting every OS, architecture, hypervisor, and container runtime immediately.
- Replacing Kubernetes feature-for-feature.
- Distributed block storage or multi-region consensus.
- Treating containers, VMs, and physical machines as equivalent security boundaries.
- Mandatory integration with another ecosystem project.

## 11. Open design decisions

1. Which OS and CPU architectures form the first tested support matrix?
2. Which operations belong in the minimal node agent?
3. What is the stable capability schema?
4. Which backend interface can represent containers and VMs without erasing important differences?
5. How are privileged adapters isolated and authorized?
6. What is the update, rollback, and recovery model for native and appliance deployments?

## 12. Compatibility and project boundaries

Version public APIs, capability schemas, workload specifications, adapter contracts, and persisted formats. Integrations with external projects should use documented, optional adapters. OpenCloud must not create circular dependencies or require another project for basic operation.
