# OpenCloud Architecture

**Status:** Initial design proposal. This document records intended boundaries and open decisions; it is not a description of implemented software.

## 1. Architectural goal

OpenCloud provides a lightweight operating layer for running workloads across one or more machines. The same basic concepts should apply in both modes:

- **Standalone mode:** one machine runs the control services and workloads. No cluster is required.
- **Cluster mode:** multiple machines run node agents and participate in a coordinated environment.

A standalone installation should not be a crippled version of the cluster. Cluster functionality is an extension of the same resource and workload model.

## 2. Conceptual components

```text
                 CLI / Dashboard / External Clients
                               |
                         Public API
                               |
                    OpenCloud Core Services
                  (desired state, policy, control)
                               |
                    Cluster Coordinator
                     (cluster mode only)
                               |
              +----------------+----------------+
              |                |                |
           Node A           Node B           Node C
          Agent             Agent             Agent
            |                 |                 |
        Runtime           Runtime           Runtime
        Workloads         Workloads         Workloads
            |                 |                 |
        Local data       Local data        Local data
```

The diagram is conceptual. It does not prescribe process boundaries or imply that these components exist yet.

### Core services

Own configuration, API boundaries, lifecycle operations, and the desired state of managed resources. In standalone mode, the core can manage the local node directly.

### Node agent

Runs on each participating machine. It should:
- Establish an authenticated node identity.
- Report health and available resources.
- Receive authorized workload operations.
- Report operation results and relevant events.
- Continue safe local behavior during temporary control-plane disconnection.

The agent must not treat an unauthenticated control message as authority.

### Workload runtime

An adapter boundary for creating, inspecting, stopping, and observing workloads. The first implementation should choose one practical runtime rather than build a runtime abstraction framework prematurely. Containerd is a candidate; the decision should follow a small technical evaluation.

### Cluster coordinator

A later component responsible for membership, resource inventory, scheduling decisions, and desired-state reconciliation. Avoid introducing distributed consensus or complex scheduling before the single-node lifecycle is proven.

### Storage and networking

Start with local volumes and host networking where appropriate. Add pluggable interfaces only when a real second implementation or concrete requirement justifies them. Distributed storage and overlay networking are later milestones, not prerequisites for the first usable release.

### API, CLI, and dashboard

The API is the contract. CLI and dashboard are clients of that contract, not separate sources of business logic. Version public interfaces and document compatibility expectations.

## 3. Resource and workload model

The initial domain model should be small and explicit:

- **Node:** a machine with a stable identity, capabilities, health, and reported capacity.
- **Workload:** a user-defined application or service with a desired lifecycle state.
- **Deployment:** a versioned workload specification and its placement intent.
- **Volume:** a declared data resource with an explicit lifecycle and ownership model.
- **Service:** a stable way to address a workload endpoint.
- **Event:** an observable record of a state transition or operational condition.

Keep logical identity separate from physical placement. A workload should be addressable independently of the machine currently hosting it.

## 4. Control loop

Prefer a declarative model:

1. A user submits a validated desired state.
2. The core stores the desired state and records the request.
3. A reconciler compares desired state with observed state.
4. Authorized operations are sent to the relevant node agent.
5. Agents report results and observed state.
6. The system exposes progress, errors, and drift to the user.

Operations should be idempotent where practical. Retries must not accidentally duplicate workloads or destructive actions.

## 5. Security boundaries

Security is foundational, not a later add-on.

- Give every node a distinct identity; support rotation and revocation.
- Authenticate and encrypt control-plane communication.
- Apply least privilege to users, agents, and workload operations.
- Validate workload specifications before execution.
- Separate user intent from authorization: a resource descriptor is not a permission or proof of trust.
- Do not expose management APIs publicly by default.
- Keep secrets out of logs and ordinary configuration output.
- Define audit events for security-sensitive changes.
- Treat network partitions and stale node state as normal failure modes.

A concrete threat model and credential lifecycle must be written before enabling remote cluster joins.

## 6. Reliability and operations

- Surface node health, workload state, and actionable error messages.
- Make control-plane restarts safe.
- Define what agents may do during disconnection.
- Preserve desired state and important metadata across restarts.
- Back up and restore control-plane state.
- Make upgrades version-aware and document rollback limits.

Do not promise high availability until failure behavior has been tested.

## 7. Proposed implementation direction

Initial candidates, subject to prototypes and review:

- **Language:** Go for the core and node agent.
- **Workload execution:** evaluate containerd as the first runtime.
- **API:** versioned HTTP/JSON initially; use gRPC internally only where it adds clear value.
- **Metadata store:** SQLite for a single-node prototype, behind a narrow persistence boundary.
- **Networking:** host networking initially; evaluate CNI compatibility for a later milestone.
- **CLI:** Go, using the same public API as other clients.
- **Dashboard:** defer until the API and lifecycle model are stable.

These are proposals, not locked dependencies. Keep interfaces small and avoid speculative plugin systems.

## 8. Explicit non-goals for the first milestone

- Replacing Kubernetes feature-for-feature.
- Building a hyperscaler or public cloud marketplace.
- Distributed block storage.
- Multi-region consensus or automatic global failover.
- Supporting every container/runtime/network backend.
- Mandatory integration with another OpenCloud-adjacent project.

## 9. Open design decisions

Resolve these with small prototypes and written tradeoffs:

1. What is the smallest useful workload specification?
2. Should the first runtime adapter target containerd directly?
3. Which local process owns the API and reconciliation loop?
4. What is the node enrollment and credential rotation flow?
5. Which metadata must survive a crash, and what is the backup format?
6. What behavior is safe when an agent loses contact with the core?

## 10. Compatibility and project boundaries

Public APIs, workload specifications, and persisted formats need explicit versions. Integrations with external projects should use documented, optional adapters. OpenCloud must not create circular dependencies or require another project for basic operation.
