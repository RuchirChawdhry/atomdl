# AtomDL

AtomDL is an experimental Windows-native download manager. Its purpose is to discover the practical limits of Windows facilities through a real application.

## Build

Install Visual Studio 2022 with Desktop development with C++, MFC for x86/x64, and the Windows SDK. Install CMake 3.25 or later.

```powershell
cmake --preset windows-x64
cmake --build --preset release
ctest --preset release
.\build\windows-x64\Release\AtomDL.exe
```

## Status

Version 0.5.0 (development until release verification). The native interface includes menus, two toolbars, a status bar, a resizable category sidebar and a report-mode list. BITS performs the actual HTTP/HTTPS transfers. Add URL creates a persistent queued entry. Select the entry and Start to choose a destination. Pause suspends the job; Start resumes it. Stop cancels it. Retry resumes a failed job or creates a new job for a cancelled entry. The priority menu controls native BITS scheduling. Properties displays native job details. BITS can continue a transfer while AtomDL is closed and the job owner is logged on, subject to service and network policy. Reopen AtomDL to finalize the file and update the catalog. Normal startup loads the catalog from `%LOCALAPPDATA%\AtomDL\database\AtomDL.edb`. Run `AtomDL.exe --demo` to see sample records.

Local mailslots are the sole application messaging transport. Use standard Windows controls and measure actual behavior before adding complexity.

See [AGENTS.md](AGENTS.md) for development instructions.

## Screenshots

The independent [Screenshots workflow](https://github.com/RuchirChawdhry/atomdl/actions/workflows/screenshots.yml) builds the application and capture utility without building or running tests. Each screenshot starts a fresh application process. Failures are logged and do not stop later captures.

Successful PNGs are committed to [screenshots/](screenshots/) on main. Each successful publication replaces the previous set; missing captures are omitted. A run with zero captures does not replace the repository images. Pull requests retain artifacts without committing images. Screenshot-only commits do not trigger either workflow.

The screenshots include demonstration records, isolated ESENT catalogs and six real BITS scenarios using a controlled loopback HTTP server. See [BITS experiments](docs/experiments/bits.md) for measured results and limitations. Use `--catalog-path "<directory>"` to open a separate catalog. See [ESENT experiments](docs/experiments/esent.md) for persistence, recovery and performance results. Use the `AtomDL-screenshots` workflow artifact for a specific run.

To capture locally:

```powershell
cmake --preset windows-x64 -DBUILD_SCREENSHOTS=ON
cmake --build --preset release --target AtomDL captureScreenshots
.\tools\screenshots\captureAll.ps1 -Executable build/windows-x64/Release/AtomDL.exe -Capture build/windows-x64/tools/screenshots/Release/captureScreenshots.exe -OutputDirectory screenshots
```

See [native interface architecture](docs/native-interface.md) for module ownership and the experimental UI protocol, and [native UI review](docs/native-ui-review.md) for the v0.2.1 visual corrections.

## Atom Inspector

Run `AtomInspector.exe` alongside AtomDL to inspect native HWND identities, atom-keyed UI state and mailslot endpoint names. Use Refresh to discover current components, or Resolve to look up a global string atom by name or hexadecimal ID. This tool is read-only. See [atom experiments](docs/experiments/atoms.md).
