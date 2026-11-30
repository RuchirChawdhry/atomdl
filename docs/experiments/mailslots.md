# Local mailslot experiments

## 001: Binary burst

Question: Can a local mailslot deliver 10,000 consecutive binary messages between two threads without loss or reordering?

Method: Create one mailslot. Open one writer handle. Send unsigned 32-bit sequence values as fast as possible from one thread. Read on the main thread using overlapped I/O. Record sent, received, missing, malformed and out-of-order counts, errors, elapsed time and throughput.

The sequence values are test measurements only. There is no reply, acknowledgement, retry, throttling or alternate transport. The two-second read timeout is a test termination condition.

Run on Windows with:

```powershell
cmake --preset windows-x64 -DBUILD_IPC_EXPERIMENTS=ON
cmake --build --preset release
ctest --preset release -R mailslot.burst -V
```

Acceptance: 10,000 messages sent and received in order, with no missing or malformed values. A different result is experimental evidence. Record the environment and observations before changing the design.

Results: Windows Server 2022, [CI run 46269276182](https://github.com/RuchirChawdhry/atomdl/actions/runs/46269276182). Attempted, sent and received: 10,000 each. Missing, malformed, out-of-order, read errors and write errors: 0 each. Elapsed: 0.0099036 s. Throughput: 1,009,730 messages/s. All three existing CI runs passed. This is a single-writer, single-reader, four-byte workload.

M002–M005 are intentionally skipped. Continue with M008, M007 and M006.

## M008: External scripting

Launch a separate Windows PowerShell process and a separate WSH JScript process. Each sends an ASCII payload to a test-owned local mailslot. PowerShell invokes the native API via P/Invoke. JScript uses FileSystemObject append mode. Read all queued datagrams and compare the exact concatenated payload.

No reply, acknowledgement, retry or fallback. Report the number of datagrams, bytes and payload for each script.

Acceptance: Each script exits successfully and the receiver obtains its exact payload. A failure is recorded as an experimental result.

Results: [CI run 46269797235](https://github.com/RuchirChawdhry/atomdl/actions/runs/46269797235), Windows Server 2022. PowerShell: 1 datagram, 17 bytes, exact payload, no read error, 3.50 s test duration. JScript: 1 datagram, 14 bytes, exact payload, no read error, 0.09 s test duration. All four tests passed.

## M007: Native control updates

Create a real MFC list view and progress bar. Send the value 63 to a local mailslot as an unsigned 32-bit integer. Receive it through overlapped I/O and update both controls on the UI thread. Read the list text and progress position back.

Acceptance: list displays 63% and the standard progress control reports 63. No custom drawing, application-defined Windows messages or acknowledgements. This test waits explicitly; continuous GUI event-loop integration belongs to M006.

Results: [CI run 46269873250](https://github.com/RuchirChawdhry/atomdl/actions/runs/46269873250), Windows Server 2022. Both native control values matched; test passed in 0.01 s. All five tests passed. Burst throughput was 1,193,920 messages/s with no missing, malformed or out-of-order messages.

## M006: MFC event-loop integration

The application opens a process-specific mailbox at `\\.\mailslot\AtomDL\UI-<PID>`. Its main thread waits for the mailslot overlapped I/O event or normal GUI input with MsgWaitForMultipleObjectsEx and INFINITE timeout. MFC idle processing and PumpMessage remain active. Each received 32-bit value updates the standard controls. The next read is armed immediately.

The integration test starts a separate sender thread after entering the event loop. It posts a normal WM_NULL solely as a synthetic GUI-input test and sends 17, 42 and 63 through the mailslot. Verify every received value against both native controls. Exit after all three values and GUI input have been processed. No application-defined window message, polling timer, acknowledgement or fallback transport.

Acceptance: All three progress updates arrive in order, the control state matches each update, normal GUI input is pumped and the frame closes cleanly.

Results: [CI run 46269999874](https://github.com/RuchirChawdhry/atomdl/actions/runs/46269999874), Windows Server 2022. The event-loop test passed in 0.13 s (includes a deliberate 50 ms sender delay). All three native control updates and synthetic GUI input were verified, and the frame closed successfully. All six tests passed. The burst test again delivered 10,000 of 10,000 in order, with 674,177 messages/s in this run. Throughput varied between 674,177 and 1,193,920 messages/s across the inspected runs; these are observations, not a guaranteed performance limit.

## Experiment lifecycle

These are one-off experiments, not routine regression tests. The default build and CTest registration exclude them. Enable `BUILD_IPC_EXPERIMENTS=ON` explicitly to reproduce measurements; configure with `OFF` to return to the normal regression suite. The dedicated completion and optimization workflows run only by explicit manual dispatch. Historical results are unchanged. Native application UI/event-loop and worker integration regression tests remain in normal CI.
