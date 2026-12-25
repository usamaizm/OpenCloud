# Contributing to OpenCloud

Thank you for your interest in OpenCloud. The project is in an early design stage, so thoughtful questions, architecture reviews, threat modeling, and small prototypes are especially valuable.

## Before starting

- Read the README and [ARCHITECTURE.md](ARCHITECTURE.md).
- Check the roadmap and existing issues to avoid duplicate work.
- For substantial changes, open an issue or discussion first so the design can be reviewed.

## Contribution principles

- Keep the core lightweight and independently useful.
- Prefer small, testable changes over broad rewrites.
- Avoid mandatory dependencies on sibling or ecosystem projects.
- Keep public interfaces explicit and versionable.
- Document tradeoffs and operational limitations.
- Never describe planned functionality as implemented.

## Pull requests

A good pull request should:
1. Explain the problem and intended behavior.
2. Keep scope focused.
3. Include tests for behavior changes.
4. Update documentation when interfaces or behavior change.
5. Note security, compatibility, migration, and operational implications where relevant.

## Code quality

The initial implementation language is expected to be Go, but the exact tooling conventions will be established with the first code contribution. Until then, avoid imposing arbitrary formatting or dependency rules on prototypes.

## Security issues

Do not publish details of an exploitable vulnerability in a public issue. Follow [SECURITY.md](SECURITY.md).

## Community

Be respectful, constructive, and open to technical disagreement. Critique ideas and implementations, not people.
