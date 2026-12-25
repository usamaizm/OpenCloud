# Workload execution (initial local backend)

OpenCloud workload specifications are versioned, fixed-size C structures. Version 1 identifies a workload, an absolute executable path, an optional absolute working directory, an argument vector, and optional CPU-time and address-space limits. Validation rejects unsupported versions, unterminated fields, relative executable paths, invalid working directories, and excessive argument counts.

The POSIX backend starts the executable directly with `execve`; it never constructs a shell command and does not invoke `sh`, `cmd.exe`, or PowerShell. The child receives a deliberately small fixed environment (`PATH=/usr/bin:/bin`, `LANG=C`) and inherits the parent's standard input/output/error streams. Core dumps are disabled. Optional CPU-time and virtual-address-space limits are applied with `setrlimit`; a zero limit means no limit is applied.

The caller owns the process handle and must initialize it to `{0, 0}` before first use. `opencloud_workload_poll` reaps completed children and reports their exit code. `opencloud_workload_stop` sends SIGTERM, waits up to one second, then sends SIGKILL and reaps the child.

## Security boundary and limitations

This is a local hosted-process primitive, not a container or VM sandbox. It does not change UID/GID, create namespaces, apply cgroups, configure seccomp, restrict filesystem or network access, capture logs, or provide a complete resource-isolation boundary. CPU-time and address-space rlimits are best-effort process limits and are not equivalent to scheduler CPU quotas or resident-memory limits. Workloads run with the OpenCloud process's OS permissions; run the agent as a dedicated unprivileged account and do not expose this primitive to untrusted callers.

The workload contract is portable, but the Windows backend currently returns an explicit unsupported result. A native CreateProcess implementation with safe Windows argument quoting and job-object limits is future work. There is no remote workload-control protocol, scheduler, persistence, restart policy, or CLI workload management yet. Never treat a workload ID as authorization.
