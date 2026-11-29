# Native interface architecture

AtomDL uses standard MFC and Win32 controls. The interface has no owner-drawn cells, custom painting or third-party GUI dependencies.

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
| src/ui/CatalogDisplay.cpp | Format typed storage records for the native list view |
| src/ui/AddUrlDialog.cpp | Native URL entry dialog and URL parsing |
| src/storage/StorageWorker.cpp | Own ESENT handles, process storage commands and publish catalog snapshots |
| src/ipc/StorageProtocol.cpp | Binary storage commands and catalog events |
| src/ipc/DatagramMailbox.cpp | Overlapped variable-length local mailslot I/O |
| src/ipc/UiMailbox.cpp | Overlapped local mailslot reads |
| resources/AtomDL.rc | Native menus, toolbar resources, bitmap images, accelerators, version resources and strings |

The frame owns controls and coordinates their layout. MFC lays out the control bars. The remaining client area contains a native static category caption, tree, divider and report list. The status bar owns a standard progress control that is visible in demo mode. The divider uses native mouse events, not custom rendering. Normal startup presents persistent records published by the storage worker. List item data stores stable database IDs. Demo mode retains its independent sample records. Date and byte sorting and category filtering use ESENT indexes; other sorting uses existing UI keys.

## Commands

View commands toggle bars and the tree, refresh the table and toggle columns. F6 moves focus between the tree and table; Ctrl+F6 toggles the sidebar. F5 refreshes the view. Ctrl+Q exits. Add URL creates a queued catalog entry. Remove deletes selected catalog entries only. Start selects a destination and creates a BITS job, or resumes an existing suspended job. Pause, Stop, Retry and Priority use native BITS operations. Open file and Open containing folder apply to completed records. Properties queries live job details or displays historical catalog values. Remove requires cancellation of an active job first.

## Messaging

The experimental UI mailslot is `\\.\mailslot\AtomDL\UI-<PID>`. Its message is a 32-bit unsigned progress value. The main thread waits for overlapped completion and GUI input with MsgWaitForMultipleObjectsEx. Nonblocking PeekMessage dispatch preserves MFC pretranslation and normal native window messages. Application updates use the mailslot, not custom window messages. The progress value updates the first demonstration record and status counts. This is a demo progress protocol. Normal startup also opens Storage-<PID> and Catalog-<PID> local mailslots; the worker owns ESENT and publishes complete typed snapshots. See [ESENT experiments](experiments/esent.md).

## Verification

- Run `ctest --preset release -V` for native control and existing mailslot tests.
- Start AtomDL without arguments for the persistent catalog.
- Start AtomDL with `--demo` for the deterministic demonstration dataset.
- The separate Screenshots workflow captures each scenario independently without running tests. See the repository screenshots directory or the workflow artifacts.
- Windows Server 2022 is the CI environment. Windows 11 desktop validation is separate.

## Scope

BITS HTTP/HTTPS downloads are implemented. No browser integration or settings backend yet. Persistent catalog operations are implemented in v0.3 Phase III. Phase IV verifies process restart, crash recovery, performance and actual external-process UI integration. The explicit catalog-path option selects an isolated catalog for tools and tests; normal startup uses LocalAppData.

## BITS transfer architecture

The BITS worker owns COM in a multithreaded apartment. Its callback object sends job notifications through a local mailslot. The storage worker creates and persists job associations through binary commands and events. The service owns networking, retries and temporary files. The storage worker owns ESENT. The main thread owns MFC. No worker accesses another worker's COM or ESENT handles.

Schema version 2 adds nullable BITS GUID, native state, priority, error context and error count. The unique GUID index excludes null values. A suspended job's GUID is committed before Resume. Transferred is recorded before Complete; Completed is recorded after successful finalization. Startup reconciles catalog jobs using GUIDs and scoped job names and re-registers callbacks. Stable-order progress events update individual list cells; category or order changes use catalog snapshots. Speed is an estimate from byte and timestamp differences. The status bar aggregates visible active records.

See [BITS experiments](experiments/bits.md) for the native API, evidence and limitations.
