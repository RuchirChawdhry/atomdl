# AtomDL development instructions

## Objective

Explore the practical limits of native Windows facilities through a functional download manager. Treat experimental results as evidence, not as failures to hide.

## Platform

- Target Windows 11 x64.
- Use C++ and C, Win32, and MFC for v0.1–v1.0.
- Use MSVC, CMake, and Windows Server 2022 CI.
- Use standard MFC and Windows controls. Do not use custom drawing.
- Prefer OS-provided functionality. Do not add third-party runtime dependencies.

## Architecture

- Use local mailslots as the sole application messaging transport.
- Use native binary messages. Do not add named pipes, custom Windows messages, acknowledgements, acknowledgement request IDs, retransmission, or fallback transports.
- Retain the normal Windows GUI message loop and native synchronization objects.
- Prefer event-driven execution. Investigate actual behavior before introducing alternatives.
- Keep state local to its owner. Use direct function calls within a component.

## Development

- Follow Commit-Driven Development (CDD).
- Define the objective and acceptance criteria before each commit.
- Make one coherent, reversible change per commit.
- Verify changes with the available tools. Record the actual verification status. Do not claim Windows execution from Linux.
- Prefer modular implementations. Avoid unnecessary defensive code, nested conditionals, and premature abstractions.
- Use explicit type declarations.
- Follow ASD-STE100 documentation style.
- Measure before optimizing. Do not add safeguards for hypothetical transport failures.
- Record experimental methods, environment, results, and observed limitations. Do not generalize beyond the evidence.
- Do not publish a release until its acceptance criteria pass.

- Experiments are one-off investigations. Preserve source, methods and observed results, but never register experimental benchmarks in default CTest or trigger them automatically on pushes or pull requests. Run IPC/optimization experiments only with `BUILD_IPC_EXPERIMENTS=ON`; maintain functional regression tests separately.
