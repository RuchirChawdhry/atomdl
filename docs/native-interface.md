# Native interface architecture

AtomDL v0.2.1 uses standard MFC and Win32 controls. The interface has no owner-drawn cells, custom painting or third-party GUI dependencies.

## Modules

| File | Responsibility |
| --- | --- |
| src/app/AtomDL.cpp | Application lifetime, native GUI dispatch and mailslot completion |
| src/app/MainFrame.cpp | Frame, command routing and layout coordination |
| src/ui/DownloadList.cpp | Report-mode list, records, numeric sorting and category filtering |
| src/ui/CategoryTree.cpp | Native category tree |
| src/ui/PaneDivider.cpp | Native static divider with mouse capture |
| src/ui/DownloadToolbar.cpp | Transfer commands |
| src/ui/ViewToolbar.cpp | View commands |
| src/ui/StatusBar.cpp | Readiness, counts and speed |
| src/ui/DemoRecords.cpp | Explicit demonstration records |
| src/ipc/UiMailbox.cpp | Overlapped local mailslot reads |
| resources/AtomDL.rc | Native menus, toolbar resources, bitmap images, accelerators, version resources and strings |

The frame owns controls and coordinates their layout. MFC lays out the control bars. The remaining client area contains a native static category caption, tree, divider and report list. The status bar owns a standard progress control that is visible in demo mode. The divider uses native mouse events, not custom rendering. The table owns the experimental in-memory records. Numeric sort keys are separate from formatted strings. Category selection changes the displayed records, not the underlying data.

## Commands

View commands toggle bars and the tree, refresh the table and toggle columns. F6 moves focus between the tree and table; Ctrl+F6 toggles the sidebar. F5 refreshes the view. Ctrl+Q exits. Backend commands remain disabled. No transfer engine exists yet.

## Messaging

The experimental UI mailslot is `\\.\mailslot\AtomDL\UI-<PID>`. Its message is a 32-bit unsigned progress value. The main thread waits for overlapped completion and GUI input with MsgWaitForMultipleObjectsEx. Nonblocking PeekMessage dispatch preserves MFC pretranslation and normal native window messages. Application updates use the mailslot, not custom window messages. The progress value updates the first demonstration record and status counts. This is a prototype interface, not a general download protocol.

## Verification

- Run `ctest --preset release -V` for native control and existing mailslot tests.
- Start AtomDL without arguments for the empty application.
- Start AtomDL with `--demo` for the deterministic demonstration dataset.
- The separate Screenshots workflow captures each scenario independently without running tests. See the repository screenshots directory or the workflow artifacts.
- Windows Server 2022 is the CI environment. Windows 11 desktop validation is separate.

## Scope

No actual downloads, persistence, browser integration or settings backend in v0.2. Future commits can replace the record model and individual native controls independently.
