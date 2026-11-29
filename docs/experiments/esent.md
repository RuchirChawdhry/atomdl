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

## E017: Cross-process persistence

Independent writer and reader processes compare all fields of two records. Unicode URLs, filenames and paths, a 12,000-character URL suffix, 64-bit byte counts, nullable values and timestamps survive restart exactly. [CI 46277571323](https://github.com/RuchirChawdhry/atomdl/actions/runs/46277571323).

## E018: Abrupt process termination

A child commits one record, starts an outer transaction, changes that record and inserts a second. It signals a test-only event after reading its own uncommitted write. The parent calls TerminateProcess and waits for termination. A fresh ESENT instance opens the database with its original logs and checkpoint.

The original committed record survived exactly. The pending insertion and update rolled back. Recovery and opening took 873.058 ms in [CI 46277580775](https://github.com/RuchirChawdhry/atomdl/actions/runs/46277580775) and 330.149 ms in [CI 46277629774](https://github.com/RuchirChawdhry/atomdl/actions/runs/46277629774). No custom recovery mechanism was necessary. This is a process-termination test, not a machine power-loss or storage-device failure test.

## E019: ESENT performance baseline

[CI 46277629774](https://github.com/RuchirChawdhry/atomdl/actions/runs/46277629774), Windows Server 2022, MSVC Release x64. Default ESENT parameters. Two separate temporary databases in the same benchmark process; the 100k run follows the 10k run. Each record has representative URL, filename, destination, status, bytes and timestamp fields. Insertions use an outer transaction per 1,000 records. Random lookup uses a deterministic shuffled primary-key sequence. Enumeration materializes typed records in a vector. Status range returns half the dataset. Updates each use an individual durable transaction.

| Operation | 10,000 rows (ms) | 100,000 rows (ms) |
| --- | ---: | ---: |
| Insert all | 1328.986 | 8845.244 |
| Lookup all by primary key | 472.767 | 4080.075 |
| Enumerate all | 35.692 | 284.526 |
| Enumerate completed range | 50.750 | 155.067 |
| 1,000 individual updates | 2747.179 | 2846.049 |
| Database file bytes after close | 5242880 | 40894464 |

| Working set sample (bytes) | 10,000 | 100,000 |
| --- | ---: | ---: |
| Before open | 3538944 | 7073792 |
| After open | 8425472 | 9072640 |
| After insert | 10756096 | 25231360 |
| Full enumeration | 17289216 | 84037632 |
| After updates | 13606912 | 46133248 |
| Peak working set observed | 18317312 | 98320384 |
| Private bytes during enumeration | 14569472 | 107147264 |

These are single-run measurements of the benchmark process, including C++ record allocations. They are not measurements of ESENT alone, complete GUI latency, mailslot throughput or device-independent guarantees. Batched insertion and individually committed update are different workloads. The 100k run enumerated 351,461 records/s; individual durable updates were about 351/s. Full catalog materialization measurably increases memory use. Future experiments can compare bounded enumeration and batched progress updates; no tuning is introduced here.

## E020: External process and native GUI integration

[CI 46277749715](https://github.com/RuchirChawdhry/atomdl/actions/runs/46277749715): 26/26 tests passed. The new external-process integration test took 1.08 s. It launches AtomDL with an isolated database, sends binary update and insert commands through its storage mailslot, reads native list-view cells, operates the actual Add URL modal dialog, removes an entry via the GUI, restarts the application and checks the persisted database. All steps passed.

The explicit `--catalog-path "<directory>"` option selects a different catalog root. Tests and screenshot tools own and clean up their temporary directories. The regular LocalAppData path is unchanged.

## E021: Persistent catalog screenshots

[Independent screenshot CI 46277840061](https://github.com/RuchirChawdhry/atomdl/actions/runs/46277840061) captured 19 PNGs, including five new images from actual ESENT-backed catalogs:

- 15-catalog.png
- 16-catalog-completed.png
- 17-add-url-dialog.png
- 18-catalog-size-sorted.png
- 19-catalog-added.png

The empty screenshot also uses an isolated empty ESENT database. Screenshot CI builds with tests disabled and continues after individual capture failures. The other 13 images retain the original demo scenarios. These are synthetic example records, not actual transfers.

## Remaining work

No transfer engine, network download, connection management or restart/resume behavior exists. Large catalog GUI performance and high-DPI Windows 11 behavior have not been measured. Application messages remain local binary mailslots. No third-party runtime dependency, custom recovery mechanism, polling or acknowledgement protocol was introduced.
