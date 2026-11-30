# Native state and notifications

AtomDL separates state and change delivery.

- Global atoms intern symbolic keys. HWND properties hold scalar values under
  those keys, encoded as value + 1 so zero is representable.
- Read by key with GlobalFindAtomW and GetPropW. Update with SetPropW. The
  ownership list is only for atom lifetime management, never a lookup table.
- Binary local mailslots carry commands, catalog events, transfer notifications,
  and optionally state-change notices. A state notice contains only the HWND (8 bytes), not a second copy of atom state or a delivery sequence.
- An observer creates its mailslot before launching AtomDL with
  `--state-observer <local-slot> --catalog-path <path>`. The observer blocks on
  its overlapped receive and reads current atom properties when signalled.
  For synchronous native UI commands, read the property once after the command
  returns. The observer is opt-in; it is not a general multi-client subscription
  server.
- Native COM/BITS and WinHTTP callbacks remain the source of transfer events.
  Kernel events signal pending local I/O; mailslots carry messages between
  components. Neither needs a timer to inspect atom state.
- Established local endpoints use one-way native I/O. Open handles once;
  no per-message I/O success branches, acknowledgements, retries, fallback,
  or delivery tracking. Receive buffers are preallocated. Overlapped I/O
  completion events and cancellation during teardown remain necessary.
  Variable-length protocol decoders still enforce memory bounds because
  local mailslots are also externally addressable. Tests verify exact results.

The atom application tests exercise discovery, catalog readiness, native UI
state, teardown and direct keyed-read performance without periodic sleeps.

## v0.6.4: mixed receive completion model

- The existing MFC UI thread owns one ReadFileEx operation per progress/catalog endpoint, each with its own preallocated buffer. It waits with MsgWaitForMultipleObjectsEx and MWMO_ALERTABLE, with no mailslot event handles. The APC records completion and byte count; the normal message pump consumes the borrowed buffer, updates native controls and rearms. UI changes do not execute inside the APC (avoids reentrant UI dispatch). Native GUI messages still get serviced during a burst.
- ESENT, BITS and WinHTTP each retain their existing dedicated component worker and event-based ReadFile receive loop. No extra worker or transport thread is introduced for the UI. BITS/WinHTTP native transfer callbacks remain unchanged. All senders continue to use synchronous WriteFile; WriteFileEx pools are experimental only.
- On shutdown the issuing UI thread cancels pending reads and drains their completion APCs before releasing buffers and handles. No per-message I/O success branches or transport replies.
- The existing UI and catalog tests now exercise the APC model, with an added 1,000-message native-control burst and interleaved GUI input test. No comparative GUI performance claim is made.
