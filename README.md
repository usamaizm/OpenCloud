# OpenCloud

**A lightweight, open-source platform for turning computers into cloud infrastructure.**

OpenCloud aims to make running cloud workloads as approachable as running a local application: start with one machine, then connect more machines into a coordinated cluster as your needs grow.

> **Project status:** Early foundation / design stage. The architecture and roadmap below describe intended direction, not completed functionality. OpenCloud is not yet production-ready.

## Vision

OpenCloud is the Ollama-like experience for cloud infrastructure: a simple, approachable way to run services on your own hardware, with a path from a single server to a distributed cluster.

It should be possible to:
- Run useful workloads on one computer without needing a cluster.
- Add other machines when more capacity or resilience is needed.
- Operate on-premises, at home, in a lab, or on rented servers.
- Keep control of data, infrastructure, and deployment choices.
- Automate through a stable API and a clear command-line interface.

## Design principles

1. **Local-first:** a single-node installation is a complete, useful starting point.
2. **Cluster when needed:** multiple independent machines can become one managed environment.
3. **Lightweight by default:** keep the core small; make advanced capabilities modular.
4. **Open and portable:** avoid mandatory dependence on one cloud provider or vendor.
5. **Secure by design:** explicit identities, least privilege, authenticated communication, and safe defaults.
6. **Observable and recoverable:** make system state, failures, and recovery understandable.
7. **Independent core:** integrations with other projects are optional, never prerequisites.
8. **Honest status:** clearly distinguish implemented, experimental, planned, and aspirational features.

## Intended architecture

The initial design separates a local control/runtime core from machine agents and optional cluster coordination:

- **Core:** configuration, lifecycle, API, and local orchestration.
- **Node agent:** reports machine capacity and manages workloads on its host.
- **Workload runtime:** executes applications through a replaceable runtime interface.
- **Cluster coordinator:** membership, scheduling, and desired-state coordination as a later milestone.
- **Storage and networking:** begin with local capabilities; evolve behind explicit interfaces.
- **CLI and dashboard:** approachable operator experiences built on the same API.

See [ARCHITECTURE.md](ARCHITECTURE.md) for boundaries and design questions.

## Roadmap

- [ ] Define the initial architecture and compatibility boundaries.
- [ ] Establish a minimal Go-based core and configuration model.
- [ ] Implement local node discovery and health reporting.
- [ ] Add a first workload lifecycle (inspect, start, stop, logs).
- [ ] Define authenticated node identity and secure control-plane communication.
- [ ] Introduce cluster membership and scheduling.
- [ ] Add storage and networking extensions.
- [ ] Build a dashboard and integration interfaces.

See [ROADMAP.md](ROADMAP.md). Items are goals, not claims of existing functionality.

## Ecosystem

OpenCloud is designed to stand on its own. In the future, optional integrations may allow projects such as OpenOS, FreeOS, AIOS, AIDB, AIID, AGI, and OpenC to use or extend its infrastructure. No such integration is implied to exist today, and the core must remain useful without them.

## Contributing

Early contributions are especially useful in architecture review, threat modeling, documentation, interface design, and small, testable prototypes. Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request.

## Security

Please report suspected vulnerabilities privately where possible. See [SECURITY.md](SECURITY.md).

## License

Apache License 2.0. See [LICENSE](LICENSE).
