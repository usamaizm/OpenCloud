# Contributing to OpenCloud

Thank you for your interest in OpenCloud. The project is in an early implementation stage, so thoughtful questions, architecture reviews, threat modeling, and small prototypes are especially valuable.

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

## Language and build

- The initial implementation baseline is **ISO C17**.
- Use CMake for configuring and building the project.
- Use CTest for automated tests.
- GCC and Clang are the initial compiler targets; keep code portable and avoid compiler-specific extensions in public interfaces. MSVC compatibility will be validated as the build matures.
- Keep platform-specific headers and system calls inside `src/platform/`; portable core code must not depend on a particular OS.
- Third-party dependencies require a clear need, security review, and portability rationale.

Typical local build:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## C quality and safety

- Make ownership and lifetime of allocated memory explicit.
- Check return values and validate external input.
- Avoid undefined behavior, unchecked size arithmetic, and unbounded buffers.
- Initialize structures and use fixed-width integer types for serialized or public protocol fields.
- Keep privileged operations behind explicit interfaces; do not add implicit privilege escalation.
- Add tests for platform-independent behavior and isolate tests that need host privileges.
- Keep the hosted and any future freestanding/bare-metal build profiles distinct.

## Pull requests

A good pull request should:
1. Explain the problem and intended behavior.
2. Keep scope focused.
3. Include tests for behavior changes.
4. Update documentation when interfaces or behavior change.
5. Note security, compatibility, migration, and operational implications where relevant.

## Security issues

Do not publish details of an exploitable vulnerability in a public issue. Follow [SECURITY.md](SECURITY.md).

## Community

Be respectful, constructive, and open to technical disagreement. Critique ideas and implementations, not people.
