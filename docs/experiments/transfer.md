# v0.6 — BITS and WinHTTP experiments

AtomDL uses C++23, MFC, MSVC, CMake and Windows APIs. COM automation is scheduled for v0.7.

## Method

Use the existing native Winsock loopback HTTP fixture. Each workload verifies the response bytes rather than treating request completion as success. Run BITS and WinHTTP against the same payload. Record timings using steady_clock; E13 records process CPU time, peak working set, throughput, and BITS service CPU/private memory when access is available. The service can host other work; its counters are not exclusive to the experiment. Memory peak includes the in-process fixture and previous requests. Network throughput is loopback, not internet throughput.

Build and run on Windows:

```powershell
cmake --preset windows-x64
cmake --build --preset release
ctest --preset release -V -R '^(transfer\.|bits\.persistence)'
```

## Scope and acceptance

| ID | Current workload | Acceptance |
| --- | --- | --- |
| E01 | Three 1024-byte JSON requests | Exact payload, latency |
| E02 | 100 HTML URLs, concurrency 8 | Exact payload for every request |
| E03 | Unknown-length JSON in dynamic mode | Exact payload |
| E04 | Bearer header | Authenticated payload |
| E05 | HTML then CSS, JS, SVG fixture dependencies | Exact bytes and total resource-loading time |
| E06 | 1000 distinct BMP URLs, concurrency 16 | Exact payload for every request |
| E07 | Three 4096-byte ranges | Exact selected bytes; proxy for video seeking |
| E08 | Valid ZIP end record and central directory | Exact selected directory bytes |
| E09 | Unknown-length RSS XML | Exact payload |
| E10 | POST echo and BITS generic-body capability rejection | Exact reply; native BITS upload-reply still outstanding |
| E11 | Three concurrent child processes per engine | Exact files; peak concurrent GETs and elapsed time |
| E12 | Existing BITS persistence test and WinHTTP MFC process-kill/restart test | Correct final file and catalog state |
| E13 | Three 8 MiB resources | Exact payload; comparative resource/timing counters |
| E14 | Shared fetch API and sink | Exact bytes and correct incremental capability |

## Initial verified baseline

[Windows CI run 46377935796](https://github.com/RuchirChawdhry/atomdl/actions/runs/46377935796), commit 7b90817: E01, E03, E04, E07, E09 and E14 passed. Median E01: BITS 78.32 ms, WinHTTP 1.41 ms. E03: 120.06 vs 6.35 ms. E04: 78.65 vs 6.34 ms. E09: 128.34 vs 6.51 ms. These are preliminary results with small samples, a synchronous WinHTTP implementation and a 20 ms BITS completion polling interval. The subsequent asynchronous WinHTTP implementation is a separate revision and must be measured separately.

## Limitations

- E03 and E09 test unknown-length responses, not changing server state or comprehensive REST semantics.
- E05 is a known dependency graph, not a browser parser or renderer. E07 tests byte seeking rather than video decoding.
- E10 does not establish native BITS upload-reply support.
- The fixture closes HTTP connections; session reuse does not establish persistent socket reuse.
- WinHTTP range recovery depends on an unchanged strong ETag and known length. Otherwise a full response restarts the transfer.
- Finalization and ESENT commit are not atomic across the file system and catalog.
- No unmeasured values are reported. A passing earlier revision does not verify later commits.
