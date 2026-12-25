# Deployment Model

**Status:** Design proposal. Platform coverage is an objective; only explicitly tested targets should be called supported.

## Principle

OpenCloud must be deployable across heterogeneous infrastructure. Its architecture must not assume that it always runs inside a particular OS distribution, container runtime, virtual machine, or cloud provider.

Separate:

- **OpenCloud's own deployment:** the environment hosting its control plane or node agent.
- **Managed infrastructure:** the resources and workloads OpenCloud controls.
- **Workload execution backend:** the mechanism used to execute a workload.

These are related but independent dimensions.

## Implementation portability

The initial hosted implementation uses ISO C17 and CMake. Portable core code must avoid assumptions about a specific operating system, while OS-specific discovery and operations remain behind platform interfaces. GCC and Clang are the initial compiler targets; MSVC compatibility is planned and must be validated before it is claimed.

A hosted C17 executable is not a freestanding bare-metal system. Bare-metal deployment requires a separate target profile covering boot/startup, memory management, hardware drivers, platform initialization, and recovery. It must be developed and tested as its own implementation track.

## Deployment forms

| Form | Description | Key constraints |
|---|---|---|
| Bare metal | Native installation, installer, or bootable appliance | Hardware support, boot/recovery, firmware, drivers |
| OS service | Native daemon/service on an existing OS | Service manager, permissions, filesystem, networking |
| Container | OCI image for a supported role | Namespaces, cgroups, capabilities, mounts, host access |
| Virtual machine | Guest installation or VM appliance | Virtual hardware, snapshots, guest tools |
| Hypervisor host | Host service or management integration | Hypervisor API, privileged access, VM/network/storage control |
| Edge / embedded | Reduced agent on constrained hardware | Architecture, memory, storage, connectivity |

## Roles and profiles

Deployment form does not dictate role. Depending on topology and privileges, OpenCloud may run:
- A combined single-node control plane and node agent.
- A remote control plane managing multiple nodes.
- A node agent without local control-plane services.
- A reduced edge agent.
- An appliance image that boots into an OpenCloud-managed host.

Not every profile needs to be implemented at the beginning.

## Portability contract

The core should depend on portable interfaces for:
- Platform and hardware discovery.
- Process and service lifecycle.
- Workload execution.
- Storage operations.
- Network configuration and service discovery.
- VM and hypervisor operations.
- Host provisioning and recovery.

Platform adapters implement these contracts. Each adapter advertises capabilities, versions, privilege requirements, and limitations. The core must not assume an operation is available merely because a node is online.

## Security and privilege

Some operations require host or hypervisor privileges. OpenCloud must make these boundaries visible:
- Do not run the entire control plane with host-level privilege just because one adapter needs it.
- Isolate privileged helpers where practical.
- Require explicit authorization for destructive or host-wide operations.
- Document container capabilities, mounts, and host namespaces.
- Treat hypervisor management credentials as high-value secrets.
- Fail safely when capabilities or permissions are missing.

## Support policy

A platform is supported only when its installation, upgrades, core operations, security assumptions, and recovery path are tested and documented. Maintain a support matrix by OS, version, architecture, deployment form, and available adapters.

“Runs in a container” does not mean “can manage the host.” “Runs on a hypervisor” does not mean “can manage every guest.” Capabilities and permissions determine what is possible.
