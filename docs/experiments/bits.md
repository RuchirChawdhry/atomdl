# BITS experiments — v0.4

## Environment

Windows Server 2022, x64, MSVC Release. The installed QMgr.dll reports 7.8.20348.3692. Tests use a native Winsock HTTP fixture bound to loopback, deterministic bytes, and isolated temporary catalogs. The application has no custom HTTP transfer engine. WinHTTP is used for URL parsing and a test of the HTTP fixture only. BITS performs the downloads.

## Architecture

- One native BITS job per download record. The default priority is foreground; the user can choose a background priority.
- Dedicated MTA worker owns the BITS manager and job interfaces. Reference-counted COM callbacks send job notifications through local binary mailslots. Native service retries and scheduling remain authoritative.
- The ESENT worker owns the catalog. Schema migration v1 to v2 adds BitsJobId, BitsState, BitsPriority, BitsErrorContext and BitsErrorCount. ByBitsJobId is a unique index excluding nulls.
- Persist the intended destination, create a suspended job, persist its GUID, then resume. Persist Transferred before Complete. Persist Completed only after successful finalization, or reconcile a missing transferred job against the existing destination size on restart.
- Job names contain a deterministic scope derived from the absolute catalog path and the record ID. Reconnection verifies identity and associated file paths. Re-register callbacks after reopening. Paused jobs stay paused.
- MFC owns controls; progress changes update individual cells when sorting and category membership remain unchanged. Other changes use catalog snapshots. Speed and ETA use observed bytes and FILETIME timestamps, not precise network timings.

## Verified results

| Experiment | Result | Evidence |
| --- | --- | --- |
| Service and COM introspection | Service available; native manager and job interfaces accessible | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46281663951) |
| Native transfer, lifecycle, enumeration and callback worker | Passed | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46282584016) |
| Schema v1 migration, GUID lookup and persistent association | Passed, existing records preserved | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46282584016) |
| Concurrent foreground and high-priority background jobs | Peak 3 simultaneous GETs; all jobs completed | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283393348) |
| Controller exit and reconnection | 16 MiB exact payload finalized by a new controller | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283393348) |
| Interrupted HTTP response | 8 MiB exact payload, 2 GETs, 1 range request, 7135.85 ms | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283393348) |
| HTTP compatibility | Redirect and uninterrupted no-range server succeeded; unknown length failed normally and succeeded with explicit dynamic mode; 404 reported failure | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283404286) |
| Performance | All six controlled transfers completed and exact bytes verified | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283504998) |
| External GUI integration | Real Start, Save dialog, Pause, Properties, Resume, restart, 16 MiB exact payload and persisted GUID | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283576864) |
| Screenshots | 25/25 captured, six actual BITS scenarios | [CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46283730449) |

The schema fixture initially attempted to modify metadata outside a transaction, which ESENT rejected. An explicit transaction and a missing standard-library include were corrected in 01fb5ad. The corrected suite passed 36/36; the complete GUI integration suite passed 42/42.

## Performance baseline

Single run, CI 46283504998. The timer covers the transfer to the transferred state. Manager initialization: 4.31 ms. Payloads are served from memory on loopback. This measures local service/transport behavior, not internet throughput.

| Payload (MiB) | Foreground (MiB/s) | High background (MiB/s) | Foreground seconds | Background seconds |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 17.23 | 2.30 | 0.0580 | 0.4356 |
| 16 | 287.45 | 8.86 | 0.0557 | 1.8055 |
| 64 | 501.57 | 35.20 | 0.1276 | 1.8181 |

Seven to eight notifications per transfer. For the 64 MiB foreground case the controller/fixture process used 73.52 MiB working set and 67.97 MiB private bytes; the service process used 24.48 MiB working set and 11.39 MiB private bytes. Observed CPU deltas were 15.625 ms and 31.25 ms respectively. The client includes the in-memory HTTP fixture, and the service process can host other services. These are process measurements, not exclusive BITS resource consumption. No idle application memory claim is made.

## Limits and further experiments

- Windows 11 desktop, actual HTTPS servers, SMB, and reboot behavior are not experimentally verified in this release. The current application URL input accepts HTTP/HTTPS only.
- BITS can continue while the controller exits, subject to user logon and network policy. Finalization requires an active controller. A process-exit test is not a computer restart test.
- A missing transferred job and matching destination size is evidence of finalization, not cryptographic proof. No atomic transaction spans ESENT and the BITS service. Destination existence is checked before starting, but an external process can create a destination later.
- Dynamic content is explicitly enabled only in the experiment. There is no automatic fallback. The no-range test does not establish that a server supports interrupted-transfer resumption.
- Progress persistence is durable per changed record; batching is a future optimization. The displayed speed is approximate. Native callbacks are not periodic timer guarantees.
- Advanced notification intervals, segmented ranges, on-demand access, large job limits, reboot tests and bandwidth policy tuning are separate future experiments.
- Live properties include response headers when supported. Finalized jobs no longer expose live properties. The catalog retains historical state and error data, not complete header histories.

No production ESENT tuning defaults were changed. No third-party runtime dependency was introduced.
