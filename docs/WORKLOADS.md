# Workload execution and supervision

OpenCloud workload specifications are versioned, fixed-size C structures. Version 1 identifies a workload, an absolute executable path, an optional absolute working directory, an argument vector, and optional CPU-time and address-space limits. Validation rejects unsupported versions, unterminated fields, relative executable paths, invalid working directories, and excessive argument counts.

The POSIX backend starts the executable directly with `execve`; it never constructs a shell command. Each workload is placed in its own process group, and stop targets that group so ordinary descendants are terminated with the workload rather than left running. The child inherits stdin, while stdout and stderr are merged into a nonblocking capture pipe. It receives a small fixed environment (`PATH=/usr/bin:/bin`, `LANG=C`). Core dumps are disabled. Optional CPU-time and virtual-address-space limits are applied with `setrlimit`.

The Windows backend starts the specified executable directly with `CreateProcessW`, using UTF-8-to-UTF-16 conversion and Microsoft CRT-compatible argument quoting; it does not invoke a command interpreter. A restricted inherited-handle list exposes only the workload's stdout/stderr pipe; stdin is redirected to the Windows `NUL` device. Every process is assigned while suspended to a Job Object configured with `KILL_ON_JOB_CLOSE`; optional per-process user CPU-time and process-memory limits are applied there. Workload stop terminates the Job Object, so child processes in the job are terminated too. Output is drained without blocking from an anonymous pipe. These controls are OS process controls, not a security sandbox; workloads still run under the supervisor's Windows account and token.

## Supervisor and CLI

The POSIX foreground supervisor owns the workload manager and child process handles. CLI invocations are short-lived clients of a local Unix-domain stream socket. The socket is created with mode 0600, and the durable state and lock files are owner-only. Access is therefore limited by local filesystem permissions to the supervisor's OS user; this is not a cryptographic authentication protocol and must not be exposed through a network proxy.

On Windows, the foreground supervisor uses a local named pipe whose name must begin with `\\\\.\\pipe\\`. The pipe DACL grants access to the object owner, LocalSystem, and local Administrators; remote named-pipe clients are rejected. The state snapshot uses the same version-2 little-endian format, a write-through temporary file, and atomic replacement. On load, the state file must be owned by the supervisor account and its DACL may contain only that account, LocalSystem, and local Administrators. A per-state-path local mutex prevents concurrent supervisors. This is local OS access control, not cryptographic client authentication. Keep the state file's parent directory protected from untrusted writes, do not proxy the pipe, and do not grant untrusted users access to the supervisor account.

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
opencloud workload delete --socket /tmp/opencloud-workloads.sock hello
```

On Windows, create a directory under the current user's profile with restrictive NTFS permissions, then use a local pipe name:

```powershell
opencloud workload supervisor --socket "\\.\pipe\OpenCloudWorkloads" --state "$env:LOCALAPPDATA\OpenCloud\workloads.state"
opencloud workload submit --socket "\\.\pipe\OpenCloudWorkloads" --id hello --exec "$env:WINDIR\System32\whoami.exe"
opencloud workload start --socket "\\.\pipe\OpenCloudWorkloads" hello
opencloud workload logs --socket "\\.\pipe\OpenCloudWorkloads" hello
```

Arguments are passed as individual argv entries; no shell expansion or quoting occurs. Repeat `--arg` to supply more arguments. Optional `--cpu SEC` and `--memory BYTES` configure process limits. The supervisor refreshes active workloads and drains their combined stdout/stderr into a 4 KiB per-workload buffer; excess output is discarded and reported as truncated. Logs are retained in the state snapshot.

The supervisor serializes requests and process lifecycle operations. It allows one supervisor to hold a given state file at a time using an advisory lock. The manager has a fixed capacity of 64 records. `workload delete` removes accepted or terminal records and reclaims their slots; running workloads must be stopped first. The service is foreground-only and should be managed by the host's service manager in production.

### systemd deployment (Linux)

The repository includes `packaging/systemd/opencloud-workload-supervisor.service` as an example foreground-service deployment. Install the OpenCloud binary at `/usr/bin/opencloud`, create a dedicated unprivileged `opencloud` user and group, install the unit, then enable it:

```sh
sudo install -D -m 0644 packaging/systemd/opencloud-workload-supervisor.service \
  /etc/systemd/system/opencloud-workload-supervisor.service
sudo systemctl daemon-reload
sudo systemctl enable --now opencloud-workload-supervisor.service
sudo systemctl status opencloud-workload-supervisor.service
```

The unit uses systemd-managed runtime and state directories, a restrictive umask, no Linux capabilities, and filesystem/kernel hardening. `KillMode=control-group` asks systemd to stop remaining workload descendants when the service is stopped or restarted. Workloads run as the same unprivileged account and inherit the unit's systemd restrictions; adapt the hardening profile deliberately if workloads require additional filesystem access or OS features. Do not run this unit as root. This is an example Linux deployment unit, not a native Windows Service integration.

### Native Windows Service deployment

A native Windows Service wrapper is available for the Windows supervisor. Install it from an elevated terminal. The service runs as the restricted built-in \`NT AUTHORITY\\LocalService\` account, not as LocalSystem. Create a dedicated state directory and grant LocalService, SYSTEM, and local Administrators full control before installation:

\`\`\`powershell
$stateDir = "$env:ProgramData\\OpenCloud"
New-Item -ItemType Directory -Force $stateDir | Out-Null
icacls $stateDir /inheritance:r
icacls $stateDir /grant "NT AUTHORITY\\LOCAL SERVICE:(OI)(CI)F" "NT AUTHORITY\\SYSTEM:(OI)(CI)F" "BUILTIN\\Administrators:(OI)(CI)F"

opencloud workload service install --socket "\\\\.\\pipe\\OpenCloudWorkloads" --state "$stateDir\\workloads.state"
sc.exe start OpenCloudWorkloadSupervisor
\`\`\`

The service uses demand start and configures bounded restart delays after failures. The SCM STOP and SHUTDOWN controls request supervisor cancellation; the supervisor then stops active workloads and saves its state before reporting stopped. Workloads run with the LocalService token and inherit its permissions. The named pipe and state-file ACLs allow the service account, SYSTEM, and local Administrators; manage workloads from an elevated administrator session. Keep the state directory protected from untrusted writes.

Remove the service with \`opencloud workload service uninstall\` from an elevated terminal. This removes the service registration but deliberately leaves the state file and directory in place. Back them up or remove them separately according to your retention policy.

This is initial native SCM integration, not a Windows installer or a claim of production readiness. Validate service startup, recovery, filesystem access, and workload requirements on the target Windows image before deployment. The supervisor does not yet support per-workload identities or sandboxing.

## Durable metadata and recovery

The supervisor atomically replaces a versioned snapshot after metadata changes and as captured output advances. Snapshot and lock files are created with owner-only permissions. Snapshot format version 2 is an explicit byte encoding, not a dump of C structures: the 24-byte header and fixed-size records use little-endian unsigned 32-bit and 64-bit integers, fixed-width byte arrays for identifiers, paths and argv entries, and a fixed 4 KiB output field. The record size is specified by the format and checked exactly; reserved header bits, unknown versions, invalid state values, malformed workload specifications, truncated files, and trailing bytes are rejected. This removes compiler padding, host endianness, and pointer-size dependencies from the persisted format. The previous version-1 native-layout snapshot is not migrated automatically; preserve or remove it deliberately before upgrading if it contains metadata you need. Monotonic timestamps are meaningful only within the boot/clock domain in which they were recorded.

A workload that was marked running when the supervisor last saved state is restored as `failed` with an unknown exit code. OpenCloud never reads a persisted PID and signals it after restart: PIDs may be reused, and the new supervisor cannot reap a child it did not create. A child that survived a supervisor crash is not automatically adopted or terminated; host-level process cleanup remains an operational responsibility. Accepted workloads remain accepted and may be started explicitly after restart.

## Security boundary and limitations

This is a local hosted-process primitive, not a container or VM sandbox. It does not change UID/GID, create namespaces, apply cgroups, configure seccomp, restrict filesystem or network access, or provide a complete resource-isolation boundary. CPU-time and address-space rlimits are not equivalent to scheduler CPU quotas or resident-memory limits. Workloads run with the OpenCloud supervisor's OS permissions; run it as a dedicated unprivileged account and do not expose the socket to untrusted users.

Native Windows process execution and Job Object resource controls are implemented and have a dedicated Windows integration test. The Windows supervisor now has a named-pipe service, supervisor-account/SYSTEM/Administrators access controls, a per-state-path local mutex, and version-2 durable metadata support. The Windows named-pipe supervisor, access-control checks, durable snapshot handling, and integration tests pass the repository's Windows MSVC CI job. This validates the tested implementation path, not production readiness or every Windows configuration. Log separation, log rotation, restart policies and remote workload control remain future work. Never treat a workload ID as authorization.
