# M009 — native completion routines (v0.6.4)

Compare ReadFile/event completion and ReadFileEx/APC completion against synchronous WriteFile and overlapped WriteFileEx. All four combinations use one local mailslot, a persistent sender handle, one reader, one writer and preallocated binary payloads. No application acknowledgement, retry, file payload or request/reply barrier. The writer submits all messages without waiting for individual callbacks. WriteFileEx drains native completion routines in an alertable wait only after submission. ReadFileEx rearms directly in its completion routine; no event or GetOverlappedResult call on that path.

Three rotated rounds per workload: 10,000 × 4 bytes, 10,000 × 256 bytes, 100,000 × 4 bytes. Verify exact bytes and ordering after delivery, and record native submission/completion errors in the test. A finite read timeout and CTest deadline bound failed experiments; these are not polling or production safeguards. Report submission time, writer callback drain time, last-receive time, overall time, CPU, one-way median/p95/p99 latency and messages/s. Queueing delay is included in latency; no latency value represents a round trip. The Ex writer uses a distinct persistent OVERLAPPED and payload for every in-flight operation. These native callbacks are I/O lifetime notifications, not receiver acknowledgements.

Reference: [Mailslot Operations](https://learn.microsoft.com/en-us/windows/win32/ipc/mailslot-operations), [ReadFileEx](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-readfileex), [WriteFileEx](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-writefileex).

Run:

```powershell
cmake --preset windows-x64 -DBUILD_SCREENSHOTS=OFF -DBUILD_IPC_EXPERIMENTS=ON
cmake --build --preset release --target mailslotCompletion
ctest --preset release -V -R '^mailslot\.completion\.'
```

M009/M010 remain experiments; the selected v0.6.4 production model uses ReadFileEx for MFC UI receives, ReadFile for backend workers, and synchronous WriteFile everywhere. See the [dedicated workflow](https://github.com/RuchirChawdhry/atomdl/actions/workflows/mailslot-completion.yml) for raw results.

## M010 — reusable WriteFileEx operation pool

Retain ReadFile/event completion on the receiving thread and compare WriteFileEx with one operation slot per message (count-sized control) against capacities 1, 16, 64, 256, 1024 and 4096. Use the same writer implementation, data generation, receiver and validation in all profiles. Each slot owns an OVERLAPPED and a 256-byte payload buffer; the native write completion routine returns that slot to the issuing thread's free stack. There is no inter-thread lock, acknowledgement or receiver dependency. The writer enters a blocking alertable wait only when all slots are in flight or when draining the final callbacks. One-slot mode is deliberately a serialized native completion control, not a proposed production setting.

Report the same timings and integrity metrics as M009, plus pool capacity, reserved slot/free-stack bytes (not whole-process memory), peak occupied slots, pool-exhaustion waits, and complete-operation throughput including callback drain. Three rotated rounds for each of the same three workloads. Per-message latency begins immediately before submission; time waiting for an available slot is included in producer/overall time, not that latency metric. The receiver/test instrumentation uses preallocated arrays common to every profile. Native completion is necessary for safe buffer reuse, not delivery acknowledgement.

```powershell
ctest --preset release -V -R '^mailslot\.pool\.'
```

## M011 — application integration

Use the mixed completion model documented in [native state and notifications](../native-state-notifications.md). Verify MFC startup, progress updates, message pump, 1,000 ordered native-control updates with interleaved GUI input, ESENT catalog events and shutdown. Backend event-loop tests exercise the unchanged ReadFile workers. No WriteFileEx pool is used in production.

## Experiment lifecycle

These are one-off experiments, not routine regression tests. The default build and CTest registration exclude them. Enable `BUILD_IPC_EXPERIMENTS=ON` explicitly to reproduce measurements; configure with `OFF` to return to the normal regression suite. The dedicated completion and optimization workflows run only by explicit manual dispatch. Historical results are unchanged. Native application UI/event-loop and worker integration regression tests remain in normal CI.
