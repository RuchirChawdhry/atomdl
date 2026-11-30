# Native state and notifications

AtomDL separates state and change delivery.

- Global atoms intern symbolic keys. HWND properties hold scalar values under
  those keys, encoded as value + 1 so zero is representable.
- Read by key with GlobalFindAtomW and GetPropW. Update with SetPropW. The
  ownership list is only for atom lifetime management, never a lookup table.
- Binary local mailslots carry commands, catalog events, transfer notifications,
  and optionally state-change notices. A state notice contains HWND, PID and
  a monotonic revision, not a second copy of atom state.
- An observer creates its mailslot before launching AtomDL with
  `--state-observer <local-slot> --catalog-path <path>`. The observer blocks on
  its overlapped receive and reads current atom properties when signalled.
  For synchronous native UI commands, read the property once after the command
  returns. The observer is opt-in; it is not a general multi-client subscription
  server.
- Native COM/BITS and WinHTTP callbacks remain the source of transfer events.
  Kernel events signal pending local I/O; mailslots carry messages between
  components. Neither needs a timer to inspect atom state.

The atom application tests exercise discovery, catalog readiness, native UI
state, teardown and direct keyed-read performance without periodic sleeps.
