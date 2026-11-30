# BITS optimization — v0.6.1

This revision retains native C++23/MFC and the existing BITS and WinHTTP adapters.
The ordinary BITS fetch path waits on COM completion notifications and a cancellation
event; periodic 20 ms polling is available only as a historical benchmark control.
The persistent application download worker already used native callbacks and is not
converted into a fetch-style ephemeral worker.

## Profiles

| Profile | Completion | Delivery |
| --- | --- | --- |
| bits_poll_final | 20 ms state checks | Complete, then read destination |
| bits_callback_final | COM terminal notification | Complete, then read destination |
| bits_poll_temp | 20 ms state checks | Read BITS temporary file, then cancel |
| bits_callback_temp | COM terminal notification | Read BITS temporary file, then cancel |
| winhttp | Native asynchronous callbacks | Incremental response |

All BITS profiles use a GUID-named directory reserved for each request to avoid the
filename-reuse race observed in v0.6. The polling control reproduces the completion
strategy, not the old unsafe path allocator. The temporary mode reads only after
the job is transferred and closes its handle before cancelling. It never presents
a completed-file read as incremental streaming.

## Experiments

- O01: 20 callback transfers, four concurrent workers. Require actual terminal
  notifications and one post-notification state query per request.
- O02: compare finalized and temporary delivery for three 8 MiB files, and verify
  a 4 KiB range read from the temporary file.
- O03: three distant 64 KiB ranges within a 16 MiB resource, then repeat an
  earlier range using the same native on-demand job. Verify exact bytes, reported
  filled-range coverage, callbacks and no repeat transfer. The total reported
  transferred bytes must remain below the original resource size.
- O04: 1 KiB latency, 30 requests per profile per round, three rounds.
- O05: 1,000 distinct 128-byte resources per profile, 16 workers.
- O06: five 8 MiB requests per profile per round, three rounds.
- Cancellation: cancel an active callback-driven job via stop token/native event.
- AVI: use one on-demand BITS session for the index and four timestamp seeks
  (including a repeat), compare pixels with the native AVI decoder.

The on-demand session uses IBackgroundCopyJob5::SetProperty,
IBackgroundCopyFile6::RequestFileRanges/GetFilledFileRanges,
IBackgroundCopyCallback3::FileRangesTransferred and
IBackgroundCopyFile3::GetTemporaryName. It is a read-only experimental range
reader with one job per session, owned by its creating MTA thread. Incomplete
sessions are cancelled on destruction; no partially populated file is finalized.

## Methodology

Rotate profiles between rounds and recreate identical endpoints. Report
median/p95/p99 latency, first delivery latency, elapsed time, throughput,
client-and-fixture CPU time, peak process working set, callback count and state
query count. A profile must return exact bytes. The working set is the process
lifetime peak, not isolated per profile; CPU is not the total BITS service CPU.
The benchmark is controlled loopback, not Internet throughput.

No speedup is asserted until measured. See the [BITS optimization workflow](https://github.com/RuchirChawdhry/atomdl/actions/workflows/bits-optimization.yml)
for raw logs and JSONL artifacts.

## Reproduce

```powershell
cmake --preset windows-x64 -DBUILD_IPC_EXPERIMENTS=ON
cmake --build --preset release --parallel --target bitsOptimization transferVideo
ctest --preset release -V -R '^bitsopt\.'
```

The Transfer Engine Inspector exposes the eight optimization tests as additional rows. Its CSV and JSON exports include round, first-byte timing, callback and state query counts, and p95 latency when the workload provides them. The native BITS progress value is payload bytes reported by BITS, not wire-level network traffic.

## Mailslot dispatch comparison

Repeat 1 KiB latency, 8 MiB throughput and 1,000 distinct 128-byte requests with callback/finalized BITS, callback/temporary BITS and WinHTTP. Compare direct worker invocation with a binary command/completion pair through the existing local DatagramMailbox. Each client has its own worker lane, preserving concurrency. Payloads remain in the fetch worker and are checked byte-for-byte; only the 4-byte request ID and 16-byte completion record cross mailslots. The comparison includes dispatch, handle creation by ipc::Send, extra worker thread scheduling and completion delivery. It does not measure GUI rendering, ESENT commits or cross-process transport. Three matched rounds for latency and throughput; one for bulk. Startup and shutdown are included in aggregate elapsed time but not per-request latency.

## v0.6.2: mailslot hot path

The previous direct-versus-routed benchmark included two handle opens/closes and two receive-vector allocations per request. It did not transport file contents. Compare four matched paths: direct, one-shot sender + owning copy, persistent sender + owning copy, and persistent sender + borrowed view. Compile-time route selection eliminates per-request route selection. Each path still checks the same payload and completion sequence; native failure reporting is retained. The one-shot control uses the streamlined v0.6.2 send primitive (not the old redundant preflight checks).

A separate raw IPC experiment exchanges 10,000 binary 4-byte command and 16-byte response datagrams, three rotated rounds per route. There is no networking, BITS, WinHTTP, ESENT, or file transfer in this experiment. Report median, p95, p99 round-trip latency and round trips per second. This is a serial round-trip test, not the one-way burst benchmark. The matched transfer workloads still include worker scheduling and payload integrity checks. Do not interpret runner variation as a networking improvement or attribute the entire observed delta to a conditional branch.

The production BITS callback retains its local sender handle; each catalog publication reuses one handle for its batch. Worker decoders consume borrowed views before rearming. One-shot messages to independently managed endpoints remain supported. The generic sender assumes trusted nonempty local protocol-sized datagrams; OS I/O failure checks remain. No payload bytes are sent through mailslots.

## v0.6.3: one-way notification experiment

The previous request/reply experiment is historical. It introduced a completion
barrier for every transfer, unlike the application. The replacement compares
identical direct fetch workers with and without one 4-byte record-key notification
per successful transfer. The observer consumes notifications independently;
workers never wait for it, and the observer sends nothing back. File payloads
stay in the transfer worker. Report transfer latency and throughput separately
from notification latency and observer drain time. The observer verifies unique
keys after all workers finish. The raw workload sends 10,000 consecutive keys
in three rounds and checks exact ordering after receipt; no acknowledgements,
retries, alternate paths or per-message native I/O success checks. The raw
one-way result is not comparable to serial round-trip latency.

The generic and UI mailbox paths trust the established local native endpoint.
Setup failures are still reported, and native overlapped I/O events synchronize
reads. This is a deliberate operating contract: unexpected runtime I/O failures
are not retried or reported by the transport. Bounds checks on externally
addressable variable-length protocol decoders remain for memory safety.

## Experiment lifecycle

These are one-off experiments, not routine regression tests. The default build and CTest registration exclude them. Enable `BUILD_IPC_EXPERIMENTS=ON` explicitly to reproduce measurements; configure with `OFF` to return to the normal regression suite. The dedicated completion and optimization workflows run only by explicit manual dispatch. Historical results are unchanged. Native application UI/event-loop and worker integration regression tests remain in normal CI.
