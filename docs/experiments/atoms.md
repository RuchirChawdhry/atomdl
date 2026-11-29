# Native atoms — v0.5

## Architecture

- Local atoms are process-local. Global atoms are shared within a window station, subject to access restrictions. Each owned reference is released once.
- AtomDL uses a fixed vocabulary of global string atoms for nine semantic window roles, a component property key and bounded state property names. It does not intern URLs, filenames, GUIDs or per-download dynamic strings.
- Window properties encode a scalar as value + 1, reserving zero for absent. The Component property holds the role atom ID in this encoding. SelectedDownload is the ESENT ID, or zero if none or in demo mode. SortColumnPlusOne is zero for no sort. SelectionCount, ActiveCategory, SidebarVisible, SortAscending, ActiveTransfers, VisibleRows, SchemaVersion, ProcessId, DemoMode and EndpointFlags are observations, not commands.
- State is published on the UI thread after normal selection, category, sort, sidebar, catalog and progress events. These properties are not a transactional snapshot. ESENT and BITS remain authoritative for persistent records and active jobs.
- Discover enumerates top-level and descendant HWNDs and reads the semantic property. EndpointFlags publishes live endpoint types, from which the inspector derives the existing PID-qualified mailslot names. Names are not authorization or proof that an endpoint remains open.
- AtomInspector.exe is an independent native read-only utility. Refresh discovers live AtomDL windows and prints their role, HWND, PID, atom IDs, exposed state and endpoints. Resolve looks up a global name or a hexadecimal atom ID. It neither edits properties nor changes application state.
- The separate 16-byte atom protocol experiment uses global atoms held by both participants. The application continues using its existing binary protocols. No extra message transport, polling loop or persistent atom identity is introduced.
- Orderly window destruction removes properties and releases owned references. Abrupt termination can leak global references, as documented by Microsoft. The fixed vocabulary bounds distinct entries but not reference counts after repeated crashes; the program never deletes another process's references or scans/exhausts the global table. A missing global atom capability disables optional introspection without altering the transfer engine.

## Verified observations

[Windows CI run 46285704174](https://github.com/RuchirChawdhry/atomdl/actions/runs/46285704174), Windows Server 2022, MSVC Release x64. This run completed the local benchmarks, the global performance tests and the property benchmark, but failed three global lifecycle/cross-process cases with access denied. The following numbers are observed, not cross-platform guarantees.

| Operation | Operations/s |
| --- | ---: |
| Local add (4,000 names) | 835,684 |
| Local find | 922,287 |
| Local delete | 9,341,430 |
| Global add (128 names) | 920,201 |
| Global find | 1,795,110 |
| Global delete | 1,355,930 |
| Local add/find/delete cycle, 8 threads | 4,667,550 |
| Global add/find/delete cycle, 8 threads | 453,854 |
| String-key map lookup | 19,983,000 |
| Pre-resolved atom-key map lookup | 388,727,000 |
| GetProp with string | 1,278,780 |
| GetProp with atom | 4,109,050 |
| GetWindowLongPtr | 128,932,000 |
| Direct volatile member read | 1,546,790,000 |

The map atom-key test excludes atom resolution cost; it is not a like-for-like string-to-value lookup. Direct volatile reads are a microbenchmark, not a UI latency measurement. The global and local baseline use different name counts. The property test executes on an actual native HWND.

Local capacity reached 16,384 string atoms; the next add returned error 8. Local lifecycle verified Unicode, case-insensitive lookup, reference counting and immediate reuse of an ID after deletion. Global benchmarks use a bounded name set, not capacity exhaustion.

| Requested local buckets | Add/s | Find/s |
| ---: | ---: | ---: |
| 37 | 433,355 | 462,680 |
| 127 | 490,467 | 522,371 |
| 509 | 508,754 | 534,871 |
| 2,039 | 405,556 | 423,994 |

Each bucket request runs in a fresh process; the API does not expose an effective bucket-count readback here. No production bucket size is selected. The tests are single-run microbenchmarks and runner variability matters.

## Access-denied investigation

GlobalAddAtom returned error 5 in the lifecycle and cross-process tests, despite the global performance and HWND property tests succeeding. This is not evidence that global atoms are universally unavailable. The cause remains under investigation. WINSTA_ACCESSGLOBALATOMS is required for global atom operations, and job objects can restrict them. No permissions are changed by AtomDL or its tests.

The access probe records actual failure codes, and only ERROR_ACCESS_DENIED is marked as a skipped experiment where the probe fails. The security diagnostic reports process session, station, job UI flags, integrity RID and direct API results. A single hosted session does not verify behavior across different user sessions or privilege levels.

## Run on an interactive Windows desktop

```powershell
cmake --preset windows-x64 -DBUILD_SCREENSHOTS=OFF
cmake --build --preset release --parallel
ctest --preset release -R '^atoms\.' -V
.\build\windows-x64\Release\AtomDL.exe --demo
# In another terminal:
.\build\windows-x64\Release\AtomInspector.exe
```

For a normal persistent catalog, start AtomDL without arguments. The inspector is read-only. No third-party runtime dependency.

References: [Atom tables](https://learn.microsoft.com/en-us/windows/win32/dataxchg/about-atom-tables), [GlobalAddAtomW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-globaladdatomw), [Window station access rights](https://learn.microsoft.com/en-us/windows/win32/winstation/window-station-security-and-access-rights), [SetProp](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setpropw).

## Native application integration results

[CI 46286280896](https://github.com/RuchirChawdhry/atomdl/actions/runs/46286280896): 59 executed tests passed, four skipped, zero failed. The independent application test discovered all nine semantic HWNDs and five endpoint names from a real persistent catalog. Selection ID and count, category, sidebar visibility and orderly window disappearance passed. 100 sidebar toggles took 3126.4 ms including the test's 25 ms observation polling. 10,000 external property reads took 8.0807 ms. These are external observations, not isolated UI rendering costs.

The security diagnostic in this run reported session 2, WinSta0, integrity RID 12288, job membership and UI restriction flags of zero. Direct global additions for all four tested prefixes succeeded. The failures in atoms.global, atoms.cross_process, atoms.termination and atoms.protocol therefore cannot be attributed to a confirmed job UI restriction. Their access-denied probe results remain unresolved. Tests do not modify access rights.

[Independent screenshot CI 46286482388](https://github.com/RuchirChawdhry/atomdl/actions/runs/46286482388) captured all 26 screenshots. [Atom Inspector](https://github.com/RuchirChawdhry/atomdl/blob/main/screenshots/26-atom-inspector.png) was visually checked: all nine roles, the seven-row persistent catalog state and all five endpoint names appear. The screenshot workflow does not run tests.

Orderly cleanup verifies the windows are gone, not the global reference counts after a crash. Cross-session and cross-integrity comparisons still require distinct sessions or integrity levels. The v0.5 release policy permits the four named access-denied skips (atoms.global, atoms.cross_process, atoms.termination and atoms.protocol). Other skipped tests and actual failures still block publication, as do missing screenshot captures. The four experiments remain unverified; the cause of access denied is not established.
