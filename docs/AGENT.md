# OpenCloud Local Agent

**Status:** Initial foreground heartbeat process. It is not a service manager, remote cluster agent, or production daemon.

## Configuration

Create a configuration file with:

```ini
node_id=server-01
node_name=OpenCloud Server 01
heartbeat_interval_seconds=15
```

The parser accepts only these keys, rejects duplicates and unknown keys, and validates values. Node IDs are restricted to letters, digits, dot, underscore, and hyphen. Names cannot contain control characters, equals signs, or comment markers.

Configuration currently contains non-secret values. The application does not yet enforce file ownership or permissions; store it in a directory writable only by the intended operator/service account. Do not put credentials or secrets in this file.

## Commands

```sh
opencloud node init --config ./opencloud.conf --id server-01 --name "Server 01"
opencloud node info --config ./opencloud.conf
opencloud agent run --config ./opencloud.conf
```

The foreground agent emits a local heartbeat immediately and then at the configured interval. It handles Ctrl+C / termination requests and exits cleanly. The heartbeat is currently local console output only: no network listener, remote reporting, workload execution, or cluster enrollment is implemented.

## Identity caveat

The node ID is a persistent operator-assigned label. It is not a cryptographic identity, key, certificate, or proof of authorization. Secure identity provisioning, rotation, revocation, and authenticated enrollment remain future work.

## Resource reporting

The agent reports logical CPU count and physical memory where supported by the current platform implementation. Zero/unknown values mean the platform query is unavailable, not that the host has no resources.
