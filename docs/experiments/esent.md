# ESENT experiments

## E001: Native engine lifecycle

Create and initialize a real ESENT instance. Begin and end a session. Terminate the instance. Measure initialization and session/shutdown time. Use an isolated temporary directory.

Acceptance: all JET calls succeed. Results: [CI 46275495262](https://github.com/RuchirChawdhry/atomdl/actions/runs/46275495262), Windows Server 2022: initialization 85.2362 ms; session and termination 47.1193 ms. Earlier lifecycle run 46275094200 observed 147.06 ms and 54.9113 ms.

## E002: Database paths

Resolve LocalAppData through SHGetKnownFolderPath. Create a separate test directory containing logs and system subdirectories. Initialize ESENT with these locations and verify that log and checkpoint files appear there.

Acceptance: the configured paths match the expected layout and ESENT writes to both directories. Results: CI 46275495262: 4 log files and 1 system file. LocalAppData path resolved successfully.

## E003: Database lifecycle

Create AtomDL.edb in an isolated directory, close the database and engine, then construct a new instance and reopen the existing file. Measure both operations and record the size after shutdown.

Normal application startup opens or creates the LocalAppData database. Demo and test modes do not open the normal application database. UI catalog integration is not part of Phase I.

Acceptance: creation is reported once; reopening reports an existing database; both close cleanly. Results: CI 46275495262: create and close 606.413 ms; reopen and close 107.37 ms; database size 1,048,576 bytes. These are single-run observations, not performance guarantees.

## E004: Typed schema

Verify two tables, all 14 column definitions, Unicode code pages and the schema version through JET metadata calls. Reopen and verify again. Results: CI 46275485924 and 46275495262: both tables and all 14 column definitions verified; schema version 1; reopening passed.

## E005: Native indexes

Create the primary ID index and four compound indexes with ID as the tie breaker. Select every index after creation and reopening. Results: CI 46275495262: all five download indexes selected successfully after reopening. All 11 tests passed.

## E006–E012: Record operations

Each scenario creates its own temporary ESENT database. The storage module uses native typed fields, UTF-16 text, auto-incrementing IDs, and nullable numeric fields. The tests exercise the actual JET API; no simulated database or UI is involved.

| Scenario | Test | Observed result |
| --- | --- | --- |
| E006 | esent.insert | IDs 1 and 2; exact Unicode URL, filename and path; total size 9,876,543,210 bytes verified through a raw JET cursor |
| E007 | esent.get | Three exact record round trips; NULL size, empty text, missing ID and 12,000-character URL suffix passed |
| E008 | esent.enumerate | Five records; primary index order, empty catalog and cursor reuse passed |
| E009 | esent.update | Three updates; stable ID, nullable field reset, missing ID and unaffected record passed |
| E010 | esent.delete | Three deletions; absent deleted ID, other record unchanged, increasing ID and empty catalog passed |
| E011 | esent.transactions | Grouped insert/update/delete; read own writes; explicit rollback, scope rollback and commit passed |
| E012 | esent.queries | Native compound status ranges, date/size/downloaded order, NULL size ordering, index mutations and cursor reuse passed |

[Final Phase II Windows CI 46275829566](https://github.com/RuchirChawdhry/atomdl/actions/runs/46275829566): 18 of 18 tests passed (11 ESENT, 7 existing). The burst test delivered 10,000 of 10,000 messages in order at 777,176 messages/s. [Independent screenshot capture 46275829571](https://github.com/RuchirChawdhry/atomdl/actions/runs/46275829571) captured 14 PNGs.

## Phase II interface

- `storage::DownloadRecord`: typed database representation, distinct from the current UI record.
- `storage::DownloadStore`: insert, get, enumerate, update, delete, status filter, index order.
- `storage::StorageTransaction`: native transaction scope. Individual operations start a nested transaction when an outer transaction exists. An uncommitted scope rolls back.
- `ByStatus`: uses JetMakeKey, JetSeek and JetSetIndexRange on the compound index.
- `Ordered`: uses JetMove on date, total size and downloaded size indexes. NULL sizes precede known sizes in ascending traversal. ID is the tie breaker; reverse traversal reverses ties too.

The caller supplies timestamps and owns the database session. The store must be destroyed before closing its database. UI integration, storage worker ownership, mailslot protocol, performance benchmarks and abrupt-process recovery remain later phases. No release is published at this stage.

## E013–E016: Storage worker and application integration

All tests use isolated temporary databases on Windows Server 2022.

| Test | Observed result |
| --- | --- |
| esent.worker | Worker-owned database and session lifecycle, orderly shutdown and reopening passed |
| esent.commands | Binary insert, update, delete and query dispatch; Unicode and queued-command draining passed |
| esent.catalog | Empty and changed catalog snapshots, Unicode, indexed category and indexed sorting passed |
| mfc.catalog | Preseeded catalog reopening, real MFC list population, URL parsing and insertion, category selection, date index order in both directions and stable-ID deletion passed |

[Final Phase III Windows CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46276993688): 22 of 22 tests passed. The MFC catalog integration test completed in 1.05 s, including seed database creation and reopening. This is not a performance benchmark. [Independent screenshot CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46276993680): 14 PNGs captured and published.

The initial MFC catalog integration test failed. Commit da206960 separated URL extra information from the path and removed an assumption that generated IDs are consecutive after reopening. The corrected test passed.

The end-to-end test exercises the same URL parser and insertion path as Add URL, but does not automate interaction with the modal dialog. Cross-process restart persistence, crash recovery and storage benchmarks remain Phase IV work.

## Phase III architecture

- Normal startup opens the application database at %LOCALAPPDATA%/AtomDL/database/AtomDL.edb. The storage thread owns all ESENT handles and closes them before joining.
- Storage and Catalog mailslots carry binary commands and typed catalog events. Each datagram is limited to 256 KiB in this implementation. No application delivery acknowledgements, request IDs, custom Windows messages or polling.
- A startup future synchronizes thread initialization only; a native stop event allows cancellation of a failed shutdown send. Neither carries catalog messages.
- Complete snapshots use Begin, Record and End events. Database errors are displayed in the status bar. The query fields identify the selected view rather than an individual request.
- Category selection uses ByStatus; date and byte sorting uses native indexes. Combined filtering and sorting intersects the matching ID set with native index order. Global counts currently enumerate the full catalog. Optimization and larger workloads are deferred.
- Add URL parses an HTTP/HTTPS URL with WinHttpCrackUrl only; it does not contact the network. Destination and unknown size remain unset until transfer support. Remove deletes database entries, not files.
- Demo mode remains independent of the persistent catalog. Unsupported sort columns use the existing UI sort. Transfer commands remain disabled.
