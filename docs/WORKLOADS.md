# Workload execution (initial local backend)

OpenCloud workload specifications are versioned, fixed-size C structures. Version 1 identifies a workload, an absolute executable path, an optional absolute working directory, an argument vector, and optional CPU-time and address-space limits. Validation rejects unsupported versions, unterminated fields, relative executable paths, invalid working directories, and excessive argument counts.

The POSIX backend starts the executable directly with `execve`; it never constructs a shell command and does not invoke `sh`, `cmd.exe`, or PowerShell. The child receives a deliberately small fixed environment (`PATH=/usr/bin:/bin`, `LANG=C`) and inherits the parent's standard input/output/error streams. Core dumps are disabled. Optional CPU-time and virtual-address-space limits are applied with `setrlimit`; a zero limit means no limit is applied.

The caller owns the process handle and must initialize it to `{0, 0}` before first use. `opencloud_workload_poll` reaps completed children and reports their exit code. `opencloud_workload_stop` sends SIGTERM, waits up to one second, then sends SIGKILL and reaps the child.

## Security boundary and limitations

This is a local hosted-process primitive, not a container or VM sandbox. It does not change UID/GID, create namespaces, apply cgroups, configure seccomp, restrict filesystem or network access, capture logs, or provide a complete resource-isolation boundary. CPU-time and address-space rlimits are best-effort process limits and are not equivalent to scheduler CPU quotas or resident-memory limits. Workloads run with the OpenCloud process's OS permissions; run the agent as a dedicated unprivileged account and do not expose this primitive to untrusted callers.

The workload contract is portable, but the Windows backend currently returns an explicit unsupported result. A native CreateProcess implementation with safe Windows argument quoting and job-object limits is future work. There is no remote workload-control protocol, scheduler, persistence, restart policy, or CLI workload management yet. Never treat a workload ID as authorization.


## Workload manager (initial lifecycle layer)

The workload manager provides a fixed-capacity, in-memory registry of up to 64 submitted workload specifications. Workload IDs are unique within one manager lifetime. The API supports submit, start, refresh (poll), stop, and inspect-by-ID. Records expose accepted, running, exited, failed, and stopped states plus caller-supplied monotonic timestamps and exit codes.

The manager is single-owner and is not internally synchronized; the embedding service must serialize calls. Records are retained until the manager is reinitialized, so capacity is not reclaimed automatically. Timestamps are supplied by the caller and must use one monotonic clock domain. The manager does not persist records, capture output, restart processes after a host restart, or expose a CLI. After an OpenCloud restart, any surviving child-process handling remains the responsibility of the host service; this registry does not attempt unsafe PID-based recovery.


## Bounded output capture

The POSIX process backend redirects both stdout and stderr into one nonblocking pipe. The manager drains this stream during refresh and retains at most 4 KiB per record. Additional bytes are discarded and set `output_truncated`; memory use is therefore bounded independently of child output volume. Output is combined rather than separated by stream. The caller must refresh running workloads regularly to prevent the child from blocking on a full pipe. The Windows backend does not yet support output capture.

## CLI and persistence status

Workload metadata is not yet persisted, and the manager currently exists only in the lifetime of its owning process. A safe multi-command CLI requires a long-lived supervisor that owns child processes and exposes an authenticated local control socket; persisting raw PIDs and later signaling them is unsafe because PIDs can be reused and a restarted process cannot reliably reap children it did not create. CLI submit/start/stop/inspect/logs/list commands are deferred until that supervisor and its access-control boundary are implemented.
