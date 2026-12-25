# OpenCloud Node Core

**Status:** Early hosted local-node implementation. The foreground agent is experimental; this is not a remote cluster agent or production daemon.

## Configuration and persistence

The C API validates node configuration and tracks explicit in-process lifecycle state. The CLI persists non-secret settings using a strict key/value file:

```ini
node_id=server-01
node_name=OpenCloud Server 01
heartbeat_interval_seconds=30
```

Only the three documented keys are accepted. Duplicate and unknown keys are rejected. Node IDs accept letters, digits, dot, underscore, and hyphen. The default `local-node` is a development placeholder.

The current writer is a basic file write, not an atomic transaction. The program does not enforce file ownership or permissions. Store configuration in a directory restricted to the intended operator/service account. Never store credentials in this file.

## Lifecycle

Supported transitions:

```text
UNINITIALIZED --init--> INITIALIZED --start--> RUNNING --stop--> STOPPED
                                                        ^           |
                                                        |-----------|
                                                          start
```

Invalid transitions return `OPENCLOUD_NODE_ERROR_INVALID_STATE`. Node initialization does not open sockets or acquire privileges.

## Capabilities

The current platform adapter reports OS, architecture, compiler, logical CPU count, and physical memory where supported by host APIs. Zero means unavailable or unknown. Physical memory is host-reported capacity; in containers it may not equal the effective cgroup/container memory limit.

Capabilities are observations, not authorization. A future adapter must separately declare supported operations and required privileges.

## Identity and networking limitations

The configured node ID is an operator-assigned label, not a cryptographic identity. There are no keys, certificates, authenticated enrollment, network heartbeat, remote control, or cluster membership yet.

See [AGENT.md](AGENT.md) for the foreground heartbeat loop and CLI usage.
