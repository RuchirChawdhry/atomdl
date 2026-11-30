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

## MFC and visual verification

- Consult [MFC classes](https://learn.microsoft.com/en-us/cpp/mfc/reference/mfc-classes?view=msvc-170), [Class Library Overview](https://learn.microsoft.com/en-us/cpp/mfc/class-library-overview?view=msvc-170), and [MFC hierarchy chart](https://learn.microsoft.com/en-us/cpp/mfc/hierarchy-chart?view=msvc-170) before selecting a class. Prefer an existing MFC control or Feature Pack class to custom implementation. Use the documented class-specific API, not assumptions from a base control.
- Retain the VS2008 visual manager and compact classic toolbar design. Use installed Windows HICON resources; do not bundle bitmap strips or rasterize icon fonts. Verify actual icon semantics, clarity, spacing, alignment, disabled states, and layout from screenshots.
- Use WinApp CLI for all screenshots: `winapp ui screenshot -w <hwnd> --output <path> --json`. Use the default window capture; add `--capture-screen` only for popup/menu scenarios requiring screen composition. Reuse the setup action and capture approach in browser-test. Do not implement a PrintWindow, BitBlt, GDI+, or other custom capture fallback. Scenario setup and verification can use native APIs; WinApp must perform the capture.
- Upload the first screenshot before the full suite. Inspect rendered screenshots against the supplied visual references. A passing build or UI test alone is not visual acceptance. If screenshots cannot be inspected, state that limitation explicitly.

## Host-independent preflight

- Before pushing a change, run `python tools/check_source.py` on the available host. It checks application resource references and numeric IDs, version consistency, and static MFC menu resource dependencies. Do not use a Windows runner for checks that can run on the current host.
- Compile and test portable C++ logic with the available host compiler when applicable. Verify API signatures against the corresponding SDK/framework declarations; check configuration and inspect captured images locally. State separately what still requires native Windows integration.

- Experiments are one-off investigations. Preserve source, methods and observed results, but never register experimental benchmarks in default CTest or trigger them automatically on pushes or pull requests. Run IPC/optimization experiments only with `BUILD_IPC_EXPERIMENTS=ON`; maintain functional regression tests separately.
