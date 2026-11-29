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

## Remaining measurements

The full matrix is running in GitHub Actions. Candidate conclusions require completed case logs, confirmation of effective settings, and comparison with the matching baseline. No production defaults have been selected.

References: [System parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/extensible-storage-engine-system-parameters), [Meta parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/meta-parameters), [Cache parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/database-cache-parameters), [Transaction log parameters](https://learn.microsoft.com/en-us/windows/win32/extensible-storage-engine/transaction-log-parameters).
