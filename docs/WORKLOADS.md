# Workload execution and supervision

OpenCloud workload specifications are versioned, fixed-size C structures. Version 1 identifies a workload, an absolute executable path, an optional absolute working directory, an argument vector, and optional CPU-time and address-space limits. Validation rejects unsupported versions, unterminated fields, relative executable paths, invalid working directories, and excessive argument counts.

The POSIX backend starts the executable directly with `execve`; it never constructs a shell command and does not invoke `sh`, `cmd.exe`, or PowerShell. Each workload is placed in its own process group, and stop targets that group so ordinary descendants are terminated with the workload rather than left running. The child inherits stdin, while stdout and stderr are merged into a nonblocking capture pipe. It receives a small fixed environment (`PATH=/usr/bin:/bin`, `LANG=C`). Core dumps are disabled. Optional CPU-time and virtual-address-space limits are applied with `setrlimit`; a zero limit means no limit is applied.

## Supervisor and CLI

The POSIX foreground supervisor owns the workload manager and child process handles. CLI invocations are short-lived clients of a local Unix-domain stream socket. The socket is created with mode 0600, and the durable state and lock files are owner-only. Access is therefore limited by local filesystem permissions to the supervisor's OS user; this is not a cryptographic authentication protocol and must not be exposed through a network proxy.

Start the supervisor in one terminal:

```sh
opencloud workload supervisor --socket /tmp/opencloud-workloads.sock --state ./workloads.state
```

Use another terminal to submit and manage workloads:

```sh
opencloud workload submit --socket /tmp/opencloud-workloads.sock --id hello --exec /usr/bin/printf --arg 'hello from OpenCloud\n'
opencloud workload start --socket /tmp/opencloud-workloads.sock hello
opencloud workload inspect --socket /tmp/opencloud-workloads.sock hello
opencloud workload logs --socket /tmp/opencloud-workloads.sock hello
opencloud workload list --socket /tmp/opencloud-workloads.sock
opencloud workload stop --socket /tmp/opencloud-workloads.sock hello
```

Arguments are passed as individual argv entries; no shell expansion or quoting occurs. Repeat `--arg` to supply more arguments. Optional `--cpu SEC` and `--memory BYTES` configure process limits. The supervisor refreshes active workloads and drains their combined stdout/stderr into a 4 KiB per-workload buffer; excess output is discarded and reported as truncated. Logs are retained in the state snapshot.

The supervisor serializes requests and process lifecycle operations. It allows one supervisor to hold a given state file at a time using an advisory lock. The manager has a fixed capacity of 64 records; there is not yet a delete/reclaim operation. The service is foreground-only and should be managed by the host's service manager in production.

## Durable metadata and recovery

The supervisor atomically replaces a versioned snapshot after metadata changes and as captured output advances. Snapshot and lock files are created with owner-only permissions. The on-disk record encoding currently uses the local C structure layout, guarded by a format version and record-size field; it is an implementation format, not yet a cross-compiler or cross-version interchange format. Incompatible or malformed state is rejected rather than overwritten. Monotonic timestamps are meaningful only within the boot/clock domain in which they were recorded.

A workload that was marked running when the supervisor last saved state is restored as `failed` with an unknown exit code. OpenCloud never reads a persisted PID and signals it after restart: PIDs may be reused, and the new supervisor cannot reap a child it did not create. A child that survived a supervisor crash is not automatically adopted or terminated; host-level process cleanup remains an operational responsibility. Accepted workloads remain accepted and may be started explicitly after restart.

## Security boundary and limitations

This is a local hosted-process primitive, not a container or VM sandbox. It does not change UID/GID, create namespaces, apply cgroups, configure seccomp, restrict filesystem or network access, or provide a complete resource-isolation boundary. CPU-time and address-space rlimits are not equivalent to scheduler CPU quotas or resident-memory limits. Workloads run with the OpenCloud supervisor's OS permissions; run it as a dedicated unprivileged account and do not expose the socket to untrusted users.

The workload contract is portable, but process execution and supervisor IPC currently return unsupported on Windows. A native CreateProcess backend, job-object limits, named-pipe service, log separation, log rotation, workload deletion, restart policies, and remote workload control remain future work. Never treat a workload ID as authorization.
