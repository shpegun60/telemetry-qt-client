# Project recording storage

The client owns `WatchRecording`, `RecordingStore`, `RecordingHistory` and
`HistoryView`; the portable SDK and UX have no SQL dependency. The window's
Watch Start and read-once actions use these components. The low-level storage
component itself never sends a device request. See [Watch history](HISTORY.md)
for the window workflow.

One worker owns one SQLite connection. The owner submits copied metadata and
fixed-size terminal frames; no borrowed value, model index or QObject crosses
the worker boundary. Metadata made with `fromRawData` is copied explicitly.

## Storage and values

The database, its WAL/SHM and ownership lock live together under
`devices/<source-token>/recordings/<name>.sqlite` in the project. Linked path
components and linked sidecars are refused. Existing unrelated databases are
refused. The application id is `TLR1`, schema version 4. The readonly reader
also accepts versions 1 to 3. Starting an explicit new recording in an existing
v1 database transactionally adds enum metadata tables; previous raw samples and
admissions remain unchanged and their missing dictionaries stay unavailable.

Version 4 (S3-A, November 2026) records a value inside a struct or array Field
as a series of its own. `fields` gains `endpoint` (the Field's id) and `member`
(`Gain`, `Samples[3]`, `Phase[2].Offset`); `fields.id`, `samples.field` and the
enum tables hold the series key: a whole Field's id, or the Watchlist's key for
a value, `endpoint | (1 + leaf ordinal) << 32`. A new run in a version 1, 2 or
3 file adds the two columns in one transaction and sets `endpoint` to `id`,
`member` to empty: every old series is a whole Field, and no sample is
rewritten. Version 3 only ever added the indexes below (some development builds
wrote it). One FieldRead batch may hold up to 32 values of one Field. A Client
older than this refuses a version 4 file. A session's event names why it began: `admission` when
a device was admitted, `watchlist` when the Watchlist changed while recording
(each read is filed under the session of the list it was planned from, so no
sample names a field its session lacks; a change undone before the next read
begins no session).
Every writer open also makes two indexes if they are missing, without a new
version, so a Client of any version still reads the file: `events_gap` over a
run's gap events by sequence, which Trend's gap marks look up for every visible
batch (RecordingStoreCheck asserts with `EXPLAIN QUERY PLAN` that the lookup
uses it), and `batch_end` over a session's batches by end time. On a large file
the first open builds them before recording starts.
The writer takes each field's width from its admission in memory rather than
asking the database for every sample.

Keep the project on a local disk: the WAL and the lock files are not reliable in
a network folder ([PROJECTS.md](PROJECTS.md#format-and-ownership)).

A project may lie at any depth. On Windows the writer and the reader hand SQLite
the database as an extended-length path (`\\?\C:\...`, `\\?\UNC\server\...`) in
a URI that selects SQLite's `win32-longpath` VFS, and name the ownership lock the
same way; a plain path stops working once the database or a sidecar passes 260
characters, and QLockFile then leaves its lock behind. The project's own lock,
`.telemetry/project.lock`, is named the same way. Both spellings come from one
place, `app/LocalPath.cpp`, with the one check for linked path components. The
user still sees the plain path. RecordingHistoryCheck records twice into a
project whose root alone is past 260 characters and reads both runs back.

Runs, admissions, field definitions, request completions and samples have
separate identities. A field uses separate group/name strings and its native ID,
scoped by run and admission. A schema fingerprint is not a physical device ID.

Raw scalar/enum values are little-endian BLOBs of exactly 1, 2, 4 or 8 bytes.
U64/S64, NaN payloads and signed zero never pass through a plotting double.
Aggregate client/dispatch/endpoint/codec/value statuses and per-item status/value
statuses are stored separately. Missing values have NULL raw data, not zero.
Failed and drained completions retain their disposition; they are gaps for a
measurement plot even when their response contained bytes.

Version 2 adds `enum_metadata` and `enum_labels`, keyed by run/session/Field.
Codes are exact declared-width little-endian BLOBs and names are copied before
crossing the worker boundary. Each Field has at most 256 labels of at most 256
UTF-16 code units; recording admission spends at most 512 KiB on optional label
copies and marks a cut dictionary incomplete. This is a label-copy budget,
not total recorder RAM. The existing 1 MiB admission metadata bound also counts
retained vector/string/byte capacities. Aliases keep the first declared name.
The readonly reader bounds each dictionary and rejects corrupt widths,
ordinals, types and completion flags. It never refers to a live descriptor.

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

A failed SQL transaction reports accepted-but-uncommitted sequence ranges in
`RecordingStore::Progress`. This differs from a terminal response refused by
storage: the host keeps one original refused response available to copy and
requires explicit acknowledgement before starting again. The saved/accepted
counters and refused-response count describe different outcomes. Neither means
that a fatal filesystem error can retain every failed frame in memory.

## Readonly history

`RecordingHistory` owns a separate readonly worker connection and allows one
outstanding query. It never refers to a provider, Session or device. Queries
use a checked existing database under the current project; missing files are
not created. They validate application/schema identity and scalar metadata.

Results retain exact raw bytes and separate status domains. Raw range queries
have keyset continuation; nearest-sample queries use a deterministic earlier
sample tie break. Categorical cursor queries instead use the last retained
sequence/ordinal at or before the requested time, including recorded gap
events, within the same run/session. Numeric plot ranges retain first/minimum/maximum/last points per
bucket and uninterrupted segment, with explicit gaps. This is a display
envelope, not a replacement for the stored samples or an atomic device snapshot.
Boolean and enum plot ranges bypass that envelope, retaining their bounded
ordered observations and reporting partial data when the cap is reached.

The reader bounds one result to 4,096 points, 1,024 buckets and 1,000,000 decoded
matching rows. Catalogue results have at most 4,096 series. Truncation and errors
are explicit. These are result/decoding bounds, not a constant-time guarantee
for SQLite's internal scans or a slow filesystem. The window asks for at most
2,048 historical points and adds at most one visual break per point.

`HistoryView` keeps one latest main intent and one latest cursor intent over
that single reader. Tokens and project/series revisions reject old results.
Follow latest checks committed history every 500 ms while enabled; it neither
starts Watch nor creates another device FIFO. Opening a project restores local
history with following off.

The historical graph can select up to 16 Fields in one recorded run/session.
It stages the curves through the same single reader before publishing them
together. Each requested curve decodes at most 1,000,000 matching rows per
cycle; a full 16-curve cycle can therefore decode up to 16,000,000 rows. This is
a work bound, not a 500 ms timing guarantee. Published points, including visual
break markers, total at most 65,536. Hidden curves issue no plot/cursor queries.
The renderer can expand those points into at most 131,056 step vertices; these
derived corners do not cross into SQLite or the exact cursor-query path.
Colors and selection are keyed by recorded identity rather than catalog row.
The presentation keeps at most 2048 original plotting coordinates per curve
(32,768 for the full basket) so color and `k*x+b` changes can reproject locally
without another SQL query. These numeric display coordinates do not replace
the exact raw bytes in SQLite or the cursor result. Staged updates temporarily
retain the previous complete view until the replacement is ready.

## Checks

`telemetry-recording-store-checks` is a maintained headless Core/Sql target,
included by `tests/run_all.py`. It covers exact values, equal consecutive values,
separate item/value statuses, two admissions, borrowed backing overwritten after
submission, bounded backpressure, SQL lock/refusal, transaction rollback,
reopening an unclean run, path/schema refusal and owner destruction.

`telemetry-recording-history-checks` covers raw ranges, extrema, gaps, exact
cursor values, bounded continuation, WAL visibility, cancelled and obsolete
results, missing/schema refusals and owner destruction.
`telemetry-watch-recording-checks` uses a real localhost TCP device and checks
startup refusal, Stop/disconnect after accepted work and storage refusal with
an original response retained. `telemetry-history-view-checks` covers the
readonly presentation and project boundary. The native window option
`--recording-window-check` covers project choice, cancellation, chosen Fields,
Start/Stop and Close/drain.

These host checks do not establish physical hardware, power-loss, disk-full or
long-duration throughput qualification. Exact counts and final aggregate
results belong to the receipt of the tested executable.
