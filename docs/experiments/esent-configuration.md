# ESENT configuration experiments (v0.3.1)

Production ESENT parameters remain unchanged. All candidate settings are applied only by the test executable, before creating an ESENT instance, in a new process with a temporary database directory.

## Execution

[Full matrix run 46279250926](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926). Each experiment family runs independently on Windows Server 2022 (MSVC Release x64). Cases within a family run sequentially in separate processes. Each case reports the requested and effective parameter values, timings, process memory and I/O, idle CPU and thread count, database and log footprint, and recovery measurements where applicable. Rejected or ineffective configurations are not silently substituted with defaults. Each job retains raw stdout, stderr and a CSV outcome summary.

```powershell
cmake --preset windows-x64 -DBUILD_SCREENSHOTS=OFF
cmake --build --preset release --target esentConfiguration
.\tests\esent\runConfigurations.ps1 -Experiment E023 -Executable build/windows-x64/tests/esent/Release/esentConfiguration.exe
```

## Experimental matrix

| ID | Cases (including repetitions) | Workload |
| --- | ---: | --- |
| E022 | 2 | Introspect actual defaults before initialization, after initialization and after workload. |
| E023 | 12 | Default, explicit Legacy and Small; 10k and 100k records. |
| E024 | 16 | Default and cache ceilings of 1, 2, 4, 8, 16, 32 and 64 MiB. |
| E025 | 8 | Default and three supported file-cache/view-cache combinations. |
| E026 | 12 | Default and 2, 4, 8, 16 and 32 KiB page sizes. |
| E027 | 2 | Circular logging off/on; one million updates per case, batches of 1,000. |
| E028 | 14 | Default, durable batches of 1/10/100/1,000, lazy and mixed commits. |
| E029 | 24 | One factor at a time: log size (64–16,384 KiB), buffer count (64–512 sectors), asynchronous log creation off/on. |
| E030 | 12 | Checkpoint depth of 64 KiB, 1, 4, 16 and 64 MiB, plus default throughput. |
| E031 | 8 | Default and minimal resources (4 sessions, 32 tables, 64 cursors, zero temporary tables); 10k/100k records. |
| Total | 110 | |

The standard workload inserts records in durable batches of 1,000, performs randomized exact primary-key lookup, materializes the full catalog and a status-index range, and executes 1,000 individually committed updates unless the profile specifies another policy. The final harness also verifies deletion/rollback and size-index traversal. Most cases use 10,000 records and two repetitions; the million-update cases use one repetition per configuration. The resource test exercises the storage workload and CRUD/rollback checks, not every GUI test under modified settings.

Recovery-enabled profiles close the benchmark database, reopen it in a child, commit a sentinel and start an uncommitted insertion/update, then terminate the child. This verifies consistency but does not reproduce a long checkpoint backlog. Lazy/mixed commit cases additionally observe the last recovered progress value after terminating a process; process termination does not emulate power loss or prove durable storage.

## E022: Verified baseline

[Initial E022 run 46278933161](https://github.com/RuchirChawdhry/atomdl/actions/runs/46278933161): both 10k runs passed. DLL file version 6.2.20348.2849. Effective configuration 1 (Legacy), page size 4096 bytes, circular logging off, file cache off, view cache off.

| Effective parameter | Value |
| --- | ---: |
| CacheSize after init | 24 pages |
| CacheSizeMin | 1 page |
| CacheSizeMax | 2,000,000,000 pages (ceiling only) |
| CacheSize after workload | 3,325 / 3,826 pages |
| LogFileSize | 5,120 KiB |
| LogBuffers | 126 sectors |
| CheckpointDepthMax | 20,971,520 bytes |
| MaxSessions | 16 |
| MaxOpenTables | 300 |
| MaxCursors | 1,024 |
| MaxTemporaryTables | 20 |
| DbExtensionSize | 256 pages |
| OutstandingIOMax | 1,024 |

| Measurement | Run 1 | Run 2 |
| --- | ---: | ---: |
| Database open/create (ms) | 469.370 | 677.363 |
| Working set after open (bytes) | 8,581,120 | 8,388,608 |
| Private bytes after open | 6,348,800 | 6,365,184 |
| Idle threads | 9 | 11 |
| CPU during one-second idle sample (ms) | 0 | 0 |
| Insert 10k (ms) | 1,334.086 | 1,236.553 |
| Lookup 10k (ms) | 877.789 | 998.214 |
| Enumerate 10k (ms) | 26.772 | 28.771 |
| Status range 5k (ms) | 17.664 | 16.969 |
| 1,000 individual updates (ms) | 3,264.061 | 2,948.145 |
| Closed database file (bytes) | 5,242,880 | 5,242,880 |
| Closed log directory (bytes) | 26,214,400 | 26,214,400 |
| Entire directory (bytes) | 31,481,856 | 31,481,856 |

Idle CPU is a short sample, not proof of zero idle CPU. Cache ceilings are not allocated memory. I/O and memory counters cover the complete test process, not ESENT alone. Timings include typed record construction and comparisons; they are not directly comparable to the earlier v0.3 lookup-only benchmark.

The original introspection output normalized the Recovery string using a case-sensitive comparison. Its "Off/other" output is not evidence that crash recovery was disabled. Later code preserves the raw string.

## Matrix measurements

The following results are collected from completed CI job logs. Pending cases are explicitly marked.

References: [System parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/extensible-storage-engine-system-parameters), [Meta parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/meta-parameters), [Cache parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/database-cache-parameters), [Transaction log parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/transaction-log-parameters).

## Full matrix results — run 46279250926

The tables use arithmetic means of completed repetitions, rounded for readability. Operations are records/s. Memory and footprint are MiB. Only cases whose requested settings were read back successfully and whose workload completed are included in the numeric means. Read each family's results relative to its own control; runner load and timings vary across families. A workflow success alone does not imply each candidate passed.

### E022

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441688)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 9213 | 8317 | 177624 | 111843 | 337 | 419.0 | 6.04 | 16.25 | 16.21 | 5.00 | 25.00 | 30.02 | — |


### E024

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441635)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 6272 | 12986 | 269815 | 203259 | 212 | 567.3 | 6.02 | 15.43 | 16.92 | 5.00 | 25.00 | 30.02 | — |
| cache-1-10000 | 2/2 | 6002 | 4668 | 62584 | 26674 | 202 | 491.8 | 6.06 | 12.00 | 14.53 | 5.00 | 25.00 | 30.02 | — |
| cache-2-10000 | 2/2 | 6007 | 6777 | 100190 | 41044 | 209 | 485.8 | 6.15 | 12.88 | 15.25 | 5.00 | 25.00 | 30.02 | — |
| cache-4-10000 | 2/2 | 6390 | 12126 | 263744 | 201298 | 216 | 544.8 | 6.03 | 15.20 | 16.81 | 5.00 | 25.00 | 30.02 | — |
| cache-8-10000 | 2/2 | 6190 | 13553 | 268245 | 200200 | 214 | 472.1 | 6.00 | 15.68 | 16.86 | 5.00 | 25.00 | 30.02 | — |
| cache-16-10000 | 2/2 | 5827 | 16186 | 263676 | 197671 | 210 | 494.2 | 6.04 | 15.33 | 16.78 | 5.00 | 25.00 | 30.02 | — |
| cache-32-10000 | 2/2 | 6265 | 14117 | 248854 | 194477 | 207 | 495.4 | 6.03 | 15.07 | 16.84 | 5.00 | 25.00 | 30.02 | — |
| cache-64-10000 | 2/2 | 5940 | 13824 | 265795 | 199726 | 209 | 407.9 | 6.02 | 15.63 | 16.85 | 5.00 | 25.00 | 30.02 | — |


### E025

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441727)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 7832 | 9127 | 232480 | 147482 | 322 | 545.2 | 6.04 | 15.38 | 16.38 | 5.00 | 25.00 | 30.02 | — |
| filecache-0-10000 | 2/2 | 4953 | 7160 | 241011 | 158049 | 211 | 633.9 | 5.99 | 15.24 | 16.10 | 5.00 | 25.00 | 30.02 | — |
| filecache-1-10000 | 2/2 | 2878 | 209682 | 352339 | 137938 | 587 | 444.4 | 6.01 | 14.58 | 16.66 | 5.00 | 25.00 | 30.02 | — |
| filecache-2-10000 | 2/2 | 3044 | 176493 | 278298 | 220279 | 492 | 694.3 | 5.98 | 13.99 | 16.37 | 5.00 | 25.00 | 30.02 | — |


### E026

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441878)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 6865 | 11750 | 261269 | 206960 | 260 | 602.4 | 6.07 | 16.96 | 17.38 | 5.00 | 25.00 | 30.02 | — |
| page-2-10000 | 0/2 | — | — | — | — | — | — | — | — | — | — | — | — | — |
| page-4-10000 | 2/2 | 7583 | 10013 | 262119 | 206618 | 274 | 530.6 | 6.00 | 17.41 | 16.87 | 5.00 | 25.00 | 30.02 | — |
| page-8-10000 | 2/2 | 7789 | 10769 | 263038 | 212609 | 278 | 360.7 | 5.90 | 22.67 | 16.97 | 8.00 | 25.00 | 33.02 | — |
| page-16-10000 | 2/2 | 9222 | 8932 | 206372 | 153224 | 281 | 339.7 | 6.03 | 22.50 | 16.46 | 12.00 | 25.00 | 37.02 | — |
| page-32-10000 | 2/2 | 14274 | 25389 | 259729 | 209059 | 271 | 367.6 | 8.44 | 27.80 | 18.85 | 8.00 | 25.00 | 33.02 | — |

- E026-page-2-10000-1: rejected-or-ineffective; set name=DatabasePageSize requested=2048 jet=-1003.
- E026-page-2-10000-2: rejected-or-ineffective; set name=DatabasePageSize requested=2048 jet=-1003.

### E027

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441705)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| circular-off-10000 | 1/1 | 7251 | 11523 | 353552 | 252141 | 28035 | 462.0 | 6.07 | 16.55 | 17.14 | 6.00 | 290.00 | 296.02 | 298.4 |
| circular-on-10000 | 1/1 | 7862 | 10130 | 321696 | 244665 | 28224 | 450.2 | 6.02 | 16.67 | 16.80 | 6.00 | 70.00 | 76.02 | 8461.2 |


### E028

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441765)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 7092 | 12019 | 432649 | 341018 | 297 | 638.5 | 6.05 | 18.69 | 17.41 | 5.00 | 25.00 | 30.02 | — |
| commit-1-10000 | 2/2 | 7220 | 11678 | 421220 | 251794 | 299 | 565.5 | 6.02 | 19.12 | 16.91 | 5.00 | 25.00 | 30.02 | 430.1 |
| commit-10-10000 | 2/2 | 6986 | 12374 | 426114 | 306559 | 2769 | 581.1 | 6.01 | 18.26 | 16.91 | 5.00 | 25.00 | 30.02 | 360.0 |
| commit-100-10000 | 2/2 | 7089 | 11945 | 426832 | 319355 | 19479 | 620.9 | 6.02 | 18.84 | 16.98 | 5.00 | 25.00 | 30.02 | 413.5 |
| commit-1000-10000 | 2/2 | 6965 | 12096 | 431220 | 344203 | 25691 | 633.6 | 6.01 | 18.30 | 17.02 | 5.00 | 25.00 | 30.02 | 387.3 |
| commit-lazy-10000 | 2/2 | 7500 | 11023 | 407897 | 301180 | 29221 | 581.9 | 6.01 | 18.62 | 16.92 | 5.00 | 25.00 | 30.02 | 418.6 |
| commit-mixed-10000 | 2/2 | 6924 | 12061 | 418394 | 287594 | 27029 | 591.5 | 6.15 | 18.39 | 16.95 | 5.00 | 25.00 | 30.02 | 353.6 |


Observed recent progress updates lost after terminating the child: E028-commit-lazy-10000-1: 26; E028-commit-lazy-10000-2: 69; E028-commit-mixed-10000-1: 100; E028-commit-mixed-10000-2: 100.

### E029

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441741)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 8102 | 10512 | 285931 | 204191 | 412 | 525.9 | 6.03 | 16.33 | 16.11 | 5.00 | 25.00 | 30.02 | — |
| logsize-64-10000 | 2/2 | 3442 | 14138 | 382591 | 352632 | 340 | 379.3 | 6.01 | 17.98 | 16.37 | 5.00 | 11.19 | 16.21 | — |
| logsize-256-10000 | 2/2 | 6973 | 12853 | 441075 | 342995 | 398 | 333.5 | 6.02 | 18.17 | 16.85 | 5.00 | 10.75 | 15.77 | — |
| logsize-1024-10000 | 2/2 | 7590 | 11155 | 363596 | 323786 | 394 | 360.7 | 6.04 | 20.27 | 17.00 | 5.00 | 13.00 | 18.02 | — |
| logsize-4096-10000 | 2/2 | 7707 | 11118 | 360438 | 305566 | 403 | 483.1 | 6.13 | 19.98 | 16.98 | 5.00 | 24.00 | 29.02 | — |
| logsize-16384-10000 | 2/2 | 8267 | 10219 | 332656 | 310814 | 401 | 743.4 | 6.08 | 20.57 | 17.00 | 5.00 | 64.00 | 69.02 | — |
| logbuffers-64-10000 | 2/2 | 8477 | 10282 | 254045 | 191764 | 392 | 475.5 | 6.01 | 16.12 | 15.99 | 5.00 | 25.00 | 30.02 | — |
| logbuffers-128-10000 | 2/2 | 8770 | 10193 | 146275 | 70010 | 405 | 536.1 | 6.02 | 17.31 | 15.45 | 5.00 | 25.00 | 30.02 | — |
| logbuffers-256-10000 | 2/2 | 9753 | 12816 | 164612 | 66214 | 389 | 509.9 | 6.02 | 13.64 | 15.43 | 5.00 | 25.00 | 30.02 | — |
| logbuffers-512-10000 | 2/2 | 11148 | 23942 | 299279 | 185279 | 395 | 447.7 | 6.00 | 14.59 | 16.29 | 5.00 | 25.00 | 30.02 | — |
| logasync-0-10000 | 2/2 | 7635 | 12043 | 419071 | 329603 | 387 | 468.3 | 6.03 | 18.92 | 16.85 | 5.00 | 20.00 | 25.02 | — |
| logasync-1-10000 | 2/2 | 8358 | 10064 | 255315 | 206634 | 326 | 606.7 | 6.03 | 20.81 | 16.69 | 5.00 | 25.00 | 30.02 | — |


### E030

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441747)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 6981 | 11329 | 265206 | 210315 | 282 | 566.2 | 6.04 | 17.35 | 17.06 | 5.00 | 25.00 | 30.02 | — |
| checkpoint-64-10000 | 2/2 | 3604 | 19846 | 268260 | 204105 | 123 | 618.4 | 6.01 | 15.71 | 16.96 | 5.00 | 25.00 | 30.02 | 298.0 |
| checkpoint-1024-10000 | 2/2 | 4675 | 12084 | 136094 | 47513 | 178 | 732.4 | 6.01 | 14.03 | 15.86 | 5.00 | 25.00 | 30.02 | 332.8 |
| checkpoint-4096-10000 | 2/2 | 5168 | 17292 | 189295 | 98380 | 276 | 688.8 | 6.00 | 14.24 | 16.36 | 5.00 | 25.00 | 30.02 | 323.4 |
| checkpoint-16384-10000 | 2/2 | 7212 | 11003 | 262589 | 206784 | 270 | 575.5 | 6.02 | 17.54 | 16.94 | 5.00 | 25.00 | 30.02 | 320.7 |
| checkpoint-65536-10000 | 2/2 | 6398 | 14561 | 260963 | 204201 | 249 | 543.6 | 5.99 | 16.21 | 16.77 | 5.00 | 25.00 | 30.02 | 351.0 |


### E031

[Job log](https://github.com/RuchirChawdhry/atomdl/actions/runs/46279250926/job/141397441416)

| Profile / rows | Passed | Insert/s | Lookup/s | Enumerate/s | Status/s | Updates/s | Open ms | Idle private | Enum private | Enum working set | DB | Logs | Total | Recovery ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| default-10000 | 2/2 | 7181 | 12027 | 354557 | 260960 | 298 | 503.8 | 6.04 | 17.93 | 16.92 | 5.00 | 25.00 | 30.02 | — |
| default-100000 | 2/2 | 8240 | 23563 | 332602 | 281691 | 360 | 391.8 | 6.01 | 99.88 | 79.87 | 39.00 | 80.00 | 119.02 | — |
| minimal-10000 | 2/2 | 8074 | 10762 | 352335 | 265456 | 310 | 414.4 | 6.04 | 18.82 | 16.92 | 5.00 | 25.00 | 30.02 | 321.1 |
| minimal-100000 | 2/2 | 8927 | 20006 | 379458 | 284330 | 300 | 384.9 | 6.01 | 91.73 | 79.23 | 39.00 | 80.00 | 119.02 | 380.1 |


### Status at collection

Completed case outcomes: 98; successful workloads: 96; rejected or ineffective: 2; other failure or timeout: 0. Pending families: experiment (E023).

### Initial interpretation

- E024: 1–2 MiB cache ceilings reduced memory at the cost of substantial indexed read and enumeration throughput; 4–8 MiB restored much of the 10k workload performance. Repeat at 100k before selecting a ceiling.
- E025: native file caching dramatically increased warm lookup throughput on this runner, with slower insertion; memory-mapped views lowered enumeration private bytes modestly. Repeat on Windows 11 and with cold reads.
- E026: 2 KiB was rejected; 4–32 KiB accepted. Larger pages can improve insertion but change disk format and memory. Do not migrate the existing database based on this experiment alone.
- E027: circular logging retained 70 MiB of logs vs 290 MiB with it disabled after one million updates; similar update throughput. Recovery/open took 8,461 ms vs 298 ms in these single cases. Investigate the outlier with repeated crash experiments before adopting.
- E028: durable batches of 100 and 1,000 improved throughput dramatically. Individual lazy commits lost 26 and 69 recent updates; mixed lazy batches lost 100 in both runs. Prefer durable batching; a batch not yet committed can still be lost.
- E029: 256 KiB and 1 MiB logs are promising footprint/startup candidates; 64 KiB logs reduced insertion throughput. Larger buffers showed a possible insertion benefit, but timing variability requires more repetitions and combinations.
- E030: aggressive 64 KiB checkpointing slowed updates; the recovery test did not exercise a long dirty-page backlog. Keep default until a targeted recovery workload is measured.
- E031: all tested minimal-resource settings were accepted, and the configured storage workload and recovery passed. Idle private memory did not materially decrease. No resource-limit change recommended yet.
