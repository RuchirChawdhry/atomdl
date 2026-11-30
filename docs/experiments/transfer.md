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
| E03 | Three changing REST JSON revisions in dynamic mode | Exact expected revision for each engine |
| E04 | Bearer header | Authenticated payload |
| E05 | HTML then CSS, JS, SVG fixture dependencies | Exact bytes and total resource-loading time |
| E06 | 1000 distinct BMP URLs, concurrency 16 | Exact payload for every request |
| E07 | Three 4096-byte ranges plus indexed uncompressed AVI timestamp seeks | Exact ranges and pixel comparison with native AVI decoder |
| E08 | Valid ZIP end record and central directory | Exact selected directory bytes |
| E09 | Three changing RSS XML revisions | Exact expected revision for each engine |
| E10 | WinHTTP POST echo and native BITS upload-reply protocol | Exact response and observed BITS upload |
| E11 | Three concurrent child processes per engine | Exact files; peak concurrent GETs and elapsed time |
| E12 | Existing BITS persistence test and WinHTTP MFC process-kill/restart test | Correct final file and catalog state |
| E13 | Three 8 MiB resources | Exact payload; comparative resource/timing counters |
| E14 | Shared fetch API and sink | Exact bytes and correct incremental capability |

| E15 | 100 GiB virtual HTTP resource | 4 KiB at start, 4 GiB and end; exact bytes |
| E16 | 1, 2, 4, 8 segments | Exact payload; BITS independent jobs vs WinHTTP file assembly |
| E17 | Inject connection interruption | Native recovery or explicit new request; exact payload |
| E18 | BITS cost flag and current network cost | Read back policy; observe completion, no forced metered network |
| E19 | Independent competing process | Foreground request baseline and concurrent timings |
| E20 | 10 batches of 1,000 distinct tiny URLs | All 10,000 responses exact per engine |
| E21 | 20 requests with/without session reuse | Count accepted TCP sockets |
| E22 | HTTP protocol option and actual negotiated flags | Local HTTP/1.1 control; external HTTPS URL optional |
| E23 | Chunked unknown-length response | Exact payload and first delivery time |
| E24 | ETag conditional retrieval | WinHTTP 304, observe native BITS behavior |
| E25 | Large and 100 small transfers | Exact payloads and elapsed time |
| E26 | Simultaneous BITS and WinHTTP | Exact mixed-engine responses |
| Throttle | 512 KiB at 256 KiB/s | At least 1.9 s and exact bytes |

## Initial verified baseline

[Windows CI run 46377935796](https://github.com/RuchirChawdhry/atomdl/actions/runs/46377935796), commit 7b90817: E01, E03, E04, E07, E09 and E14 passed. Median E01: BITS 78.32 ms, WinHTTP 1.41 ms. E03: 120.06 vs 6.35 ms. E04: 78.65 vs 6.34 ms. E09: 128.34 vs 6.51 ms. These are preliminary results with small samples, a synchronous WinHTTP implementation and a 20 ms BITS completion polling interval. The subsequent asynchronous WinHTTP implementation is a separate revision and must be measured separately.

## Limitations

- E03 and E09 advance server state between logical requests; retries within one logical request see the same revision. These are GET-based REST/RSS experiments, not comprehensive REST semantics.
- E05 uses a known dependency graph. E07 reads selected uncompressed AVI frames by timestamp and compares them to the native AVI reader; compressed video, inter-frame dependencies and playback are not covered.
- E10 exercises a single-session loopback BITS upload fixture, not a production upload server. Native reply retrieval uses GetReplyData and is limited to small replies.
- E21 uses a persistent HTTP/1.1 fixture; other endpoints close connections. A reused session alone does not establish persistent socket reuse.
- WinHTTP range recovery depends on an unchanged strong ETag and known length. Otherwise a full response restarts the transfer.
- Finalization and ESENT commit are not atomic across the file system and catalog.
- No unmeasured values are reported. A passing earlier revision does not verify later commits.

## WinHTTP settings and inspector

In Add URL, choose WinHTTP and enter 1–16 segments and a bandwidth cap in KiB/s (0 is unlimited). The catalog stores these fields in schema v4. Segmented transfers require a known content length, strong ETag and range support. Every part must match the representation and exact Content-Range. The file is finalized only after all segments complete. Interrupted segmented files restart; sequential transfers retain validated range checkpoints. Pacing limits application delivery/read rate, not a system-wide network QoS guarantee.

Choose Tools > Transfer Engine Inspector. It discovers visible catalog counts through atom-backed properties, enumerates the user's native BITS jobs, and runs actual workload executables. Copy JSON and Export JSON preserve the raw output, exit codes and parsed measurement rows. Export CSV writes comparable measurements. Native progress bars show relative elapsed time for paired results, and E05 reports resource start and end offsets. The experiment executables are built when BUILD_TESTING is enabled and must be placed beside TransferInspector.exe. No benchmark data is preloaded.

## Reproduce

```powershell
ctest --preset release -V -R '^transfer\.'
.\build\windows-x64\Release\transferAdvanced.exe protocol https://your-http2-http3-enabled-test-server.example/resource
```

The protocol command reports negotiated flags or native errors. A plain loopback HTTP/1.1 test cannot establish HTTP/2 or HTTP/3 negotiation. Run E18 on a genuinely metered connection to observe actual scheduling; CI does not alter network settings. E15 retrieves ranges of a virtual 100 GiB resource rather than moving the entire object. E19 uses separate processes on loopback, not unrelated real-world Internet traffic.

The [Transfer experiments workflow](https://github.com/RuchirChawdhry/atomdl/actions/workflows/transfer-experiments.yml) publishes raw focused logs. Windows CI also publishes full test logs. Check the run for the exact commit before interpreting results. The initial expanded workflow at [46383395254](https://github.com/RuchirChawdhry/atomdl/actions/runs/46383395254) verified E03 and E09; the run was cancelled by a later push during E10. The native upload client trace revealed the plural BITS-Supported-Protocols header.
