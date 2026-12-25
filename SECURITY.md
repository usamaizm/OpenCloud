# OpenCloud Security Policy

OpenCloud is at an early design stage. It is not currently represented as production-ready infrastructure. Do not expose experimental deployments or management interfaces to untrusted networks.

## Reporting a vulnerability

Please report suspected vulnerabilities privately to the repository maintainers rather than posting exploit details in a public issue. Include:
- A concise description and potential impact.
- Affected commit, release, or component, if known.
- Reproduction steps or a proof of concept that avoids accessing other people's data.
- Any suggested mitigation.

If no private reporting channel is configured in the repository, contact a maintainer through a trusted private channel before disclosing details publicly.

## Security design priorities

The project intends to prioritize:
- Authenticated node identity and encrypted control traffic.
- Least-privilege authorization.
- Secure defaults and no public management endpoint by default.
- Credential rotation and revocation.
- Careful secret handling and redacted logs.
- Auditable security-sensitive operations.
- Explicit trust boundaries and safe failure behavior.

These are design goals, not claims that the current repository implements them.
