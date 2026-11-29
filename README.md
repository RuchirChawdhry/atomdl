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

## Screenshot CI

Windows CI starts the actual AtomDL executable and captures its native window at 0%, 63% and 100% progress. The two updates arrive through its local mailslot. The capture utility verifies native control state and distinct rendered progress pixels, then saves PNGs using Win32 PrintWindow and Windows GDI+.

Download the `AtomDL-screenshots` artifact from the [Windows CI runs](https://github.com/RuchirChawdhry/atomdl/actions). The screenshots show experimental progress values, not actual downloads.

To run the capture locally after building:

```powershell
.\build\windows-x64\tests\Release\captureScreenshots.exe "$PWD\build\windows-x64\Release\AtomDL.exe" "$PWD\screenshots"
```
