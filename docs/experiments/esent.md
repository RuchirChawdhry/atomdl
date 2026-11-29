# ESENT experiments

## E001: Native engine lifecycle

Create and initialize a real ESENT instance. Begin and end a session. Terminate the instance. Measure initialization and session/shutdown time. Use an isolated temporary directory.

Acceptance: all JET calls succeed. Results: pending Windows CI.

## E002: Database paths

Resolve LocalAppData through SHGetKnownFolderPath. Create a separate test directory containing logs and system subdirectories. Initialize ESENT with these locations and verify that log and checkpoint files appear there.

Acceptance: the configured paths match the expected layout and ESENT writes to both directories. Results: pending Windows CI.

## E003: Database lifecycle

Create AtomDL.edb in an isolated directory, close the database and engine, then construct a new instance and reopen the existing file. Measure both operations and record the size after shutdown.

Normal application startup opens or creates the LocalAppData database. Demo and test modes do not open the normal application database. UI catalog integration is not part of Phase I.

Acceptance: creation is reported once; reopening reports an existing database; both close cleanly. Results: pending Windows CI.

## E004: Typed schema

Verify two tables, all 14 column definitions, Unicode code pages and the schema version through JET metadata calls. Reopen and verify again. Results: pending Windows CI.

## E005: Native indexes

Create the primary ID index and four compound indexes with ID as the tie breaker. Select every index after creation and reopening. Results: pending Windows CI.
