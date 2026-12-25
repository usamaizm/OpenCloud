# OpenCloud Node Core

**Status:** Initial local-process implementation. This is not yet a daemon, remote agent, or production node identity system.

## Scope

The node core provides a small, platform-independent C API for:

- Validating a node configuration.
- Assigning an operator-provided node ID and display name.
- Discovering initial host platform information.
- Reporting logical CPU count where supported.
- Tracking explicit in-process lifecycle state.

It does not yet persist configuration or identity, collect memory capacity, run a heartbeat, communicate with a control plane, launch workloads, or acquire privileged host resources.

## Configuration

`opencloud_node_config_init()` supplies local-development defaults. Callers may override the ID and name. IDs and names must be non-empty, NUL-terminated strings that fit their fixed-size fields. Heartbeat interval must be between 1 and 3600 seconds.

The default ID `local-node` is a development placeholder. Operators must assign unique IDs before multiple nodes are enrolled in a cluster. A configured ID is not proof of identity and is not a credential.

## Lifecycle

The supported transitions are:

```text
UNINITIALIZED --init--> INITIALIZED --start--> RUNNING --stop--> STOPPED
                                                        ^           |
                                                        |-----------|
                                                          start
```

Invalid transitions return `OPENCLOUD_NODE_ERROR_INVALID_STATE`. Initialization does not start background threads, open sockets, write files, or acquire privileges.

## Capabilities

The initial report contains compile-time OS, architecture, and compiler labels plus logical CPU count when the host API can provide it. A zero memory value means unknown/not yet implemented; consumers must not interpret it as zero physical memory.

Capability values are observations, not authorization. A future adapter must separately declare supported operations and required privileges.

## Next work

Persistent identity and configuration, memory and device inventory, periodic health reporting, platform-specific node service integration, and authenticated enrollment are separate milestones.
