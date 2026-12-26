# Desired State and Reconciliation

**Status:** Version-1 declaration validation and a side-effect-free local drift evaluator are implemented. Persistence, scheduling, distributed delivery, and execution of plans are not implemented.

## Version-1 declaration

A declaration contains:

- schema version (currently 1);
- deployment ID and monotonically operator-assigned generation (nonzero);
- one explicit target node ID;
- desired workload lifecycle state (RUNNING or STOPPED);
- the existing validated version-1 workload specification (absolute executable and argv, never a shell string).

The target node is explicit in this first version. There is no placement scheduler, replica count, affinity, secret injection, volume, network, or multi-workload graph model yet. A higher generation is metadata for future ordering; this initial library does not persist declarations or compare generations across nodes.

## Dry-run evaluator

`opencloud_reconcile_evaluate()` compares one declaration with an optional observed local workload record and returns a plan:

| Desired state | Observed state | Plan |
|---|---|---|
| RUNNING | absent | create-and-start |
| RUNNING | accepted with matching specification | start |
| RUNNING | any existing state with a different specification | replace-and-start |
| RUNNING | running | no-op |
| RUNNING | exited, failed, stopped with matching specification | replace-and-start |
| STOPPED | accepted, running | stop |
| STOPPED | absent or terminal | no-op |
| either | target is another node | not-targeted |

The evaluator is pure: it does not modify the workload manager, create records, start or stop processes, delete records, write files, send network messages, or authorize an operator. A replace-and-start plan is advisory and would require a separately authorized lifecycle workflow. The caller must serialize access to any observed manager record while evaluating it.

## Recovery interaction

Coordinator restart restores trusted peer identities and last-known inventory, then resets all volatile membership leases to APPROVED. Desired declarations must not be interpreted as proof that a workload is running. Future reconciliation will need fresh worker authentication, current observed workload state, explicit authorization, and idempotent operation IDs before applying plans.

## Required next steps

1. Define a strict, atomic, versioned on-disk declaration store and generation conflict rules.
2. Add authenticated worker capability and workload observation messages, with authorization separate from TLS identity.
3. Add a policy-checked executor with idempotency keys, bounded retries, audit records, and cancellation semantics.
4. Add capability-aware placement and resource accounting; keep dry-run output available for operators.
5. Test crash/restart recovery and stale/partitioned workers without assuming that desired and observed state converge automatically.

Remote workload control remains disabled until the separate authorization and threat-model review is complete.
