# M009 — native completion routines (v0.6.4)

Compare ReadFile/event completion and ReadFileEx/APC completion against synchronous WriteFile and overlapped WriteFileEx. All four combinations use one local mailslot, a persistent sender handle, one reader, one writer and preallocated binary payloads. No application acknowledgement, retry, file payload or request/reply barrier. The writer submits all messages without waiting for individual callbacks. WriteFileEx drains native completion routines in an alertable wait only after submission. ReadFileEx rearms directly in its completion routine; no event or GetOverlappedResult call on that path.

Three rotated rounds per workload: 10,000 × 4 bytes, 10,000 × 256 bytes, 100,000 × 4 bytes. Verify exact bytes and ordering after delivery, and record native submission/completion errors in the test. A finite read timeout and CTest deadline bound failed experiments; these are not polling or production safeguards. Report submission time, writer callback drain time, last-receive time, overall time, CPU, one-way median/p95/p99 latency and messages/s. Queueing delay is included in latency; no latency value represents a round trip. The Ex writer uses a distinct persistent OVERLAPPED and payload for every in-flight operation. These native callbacks are I/O lifetime notifications, not receiver acknowledgements.

Reference: [Mailslot Operations](https://learn.microsoft.com/en-us/windows/win32/ipc/mailslot-operations), [ReadFileEx](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-readfileex), [WriteFileEx](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-writefileex).

Run:

```powershell
cmake --preset windows-x64 -DBUILD_SCREENSHOTS=OFF
cmake --build --preset release --target mailslotCompletion
ctest --preset release -V -R '^mailslot\.completion\.'
```

Experimental branch only. Production remains on the v0.6.3 transport until measurements support a choice. See the [dedicated workflow](https://github.com/RuchirChawdhry/atomdl/actions/workflows/mailslot-completion.yml) for raw results.
