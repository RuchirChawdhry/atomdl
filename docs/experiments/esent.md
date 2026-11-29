# ESENT experiments

## E001: Native engine lifecycle

Create and initialize a real ESENT instance. Begin and end a session. Terminate the instance. Measure initialization and session/shutdown time. Use an isolated temporary directory.

Acceptance: all JET calls succeed. Results: pending Windows CI.

## E002: Database paths

Resolve LocalAppData through SHGetKnownFolderPath. Create a separate test directory containing logs and system subdirectories. Initialize ESENT with these locations and verify that log and checkpoint files appear there.

Acceptance: the configured paths match the expected layout and ESENT writes to both directories. Results: pending Windows CI.
