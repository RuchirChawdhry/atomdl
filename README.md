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

Development toward v0.1.0. The first application creates a native MFC frame. It does not yet download files.

Local mailslots will be the sole application messaging transport. Use standard Windows controls and measure actual behavior before adding complexity.

See [AGENTS.md](AGENTS.md) for development instructions.
