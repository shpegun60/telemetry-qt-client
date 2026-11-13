# Project recording storage

The client owns `RecordingStore`; the portable SDK and UX have no SQL dependency.
This is the storage component for persistent Watch history. It does not by itself
start polling or add a recording action to the window.

One worker owns one SQLite connection. The owner submits copied metadata and
fixed-size terminal frames; no borrowed value, model index or QObject crosses
the worker boundary. Metadata made with `fromRawData` is copied explicitly.

## Storage and values

The database, its WAL/SHM and ownership lock live together under
`devices/<source-token>/recordings/<name>.sqlite` in the project. Linked path
components and linked sidecars are refused. Existing unrelated databases are
refused. The application id is `TLR1`, schema version 1.

Runs, admissions, field definitions, request completions and samples have
separate identities. A field uses separate group/name strings and its native ID,
scoped by run and admission. A schema fingerprint is not a physical device ID.

Raw scalar/enum values are little-endian BLOBs of exactly 1, 2, 4 or 8 bytes.
U64/S64, NaN payloads and signed zero never pass through a plotting double.
Aggregate client/dispatch/endpoint/codec/value statuses and per-item status/value
statuses are stored separately. Missing values have NULL raw data, not zero.
Failed and drained completions retain their disposition; they are gaps for a
measurement plot even when their response contained bytes.

## Bounds and completion

The default queue is 128 items / 4 MiB, with one reserved terminal frame. A full
queue retains that frame and requests a visible stop; it never overwrites an
older sample. The caller stops the next poll immediately. A fatal storage error
can still refuse a terminal frame and must be reported by the host.

Accepted is distinct from committed. Transactions contain at most 64 frames and
also commit when idle. WAL and `synchronous=FULL` are checked. Stop is requested
after accepted device work has drained, then acknowledges the final commit.
Destruction joins the storage worker; an OS-blocked filesystem is not a bounded
shutdown guarantee. No automatic retention/deletion is implemented.

## Checks

`telemetry-recording-store-checks` is a maintained headless Core/Sql target,
included by `tests/run_all.py`. It covers exact values, equal consecutive values,
separate item/value statuses, two admissions, borrowed backing overwritten after
submission, bounded backpressure, SQL lock/refusal, transaction rollback,
reopening an unclean run, path/schema refusal and owner destruction.

The 2026-11-13 Windows Qt 6.12 run passed 347 checks with zero failures or Qt
warnings. The client's aggregate suite passed 33/33 groups at this storage
checkpoint. These are local results; they do not establish physical hardware,
power-loss, disk-full or long-duration throughput qualification. Querying and
the actual recording/window workflow have their own checks.
