# Project recording storage

The store and the reader, `RecordingStore` and `RecordingHistory`, are telemetry-ux's
optional component `TelemetryUX::recording` since DQ-1e (December 2026), so a program
of one's own can record too; a program without it links no SQL, and the SDK has
none. `RecordedTraces`, what the Trend draws of a run, and `RecordedValues`, what is
kept of a value, followed with DQ-1f (`TelemetryUX::qml_recording`). They take a folder
and a name inside it. The client owns what knows projects: `WatchRecording`,
`ProjectTraces` (the traces over the open project), `ProjectRecordings`, and the layout
below (`projectRecording()`, `app/recording/Recording.hpp`). The window's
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
refused. The application id is `TLR1`, schema version 7, the only version the
writer and the reader take.

**Version 7 (22 December 2026): the compact format, about 36 bytes a sample
instead of about 215.** The format before it kept a run's 36-character UUID three
times a sample, the batch's end time twice, and every key in a second B-tree.

- **A run is an integer.** `runs.id` is the key in every other table; the UUID
  is kept once, in `runs.uuid`, and is still what the program names a run by.
- **A sample is a row of its own key**, `(run, session, field, sequence,
  ordinal)`, in a table without a rowid: one value's readings are one range of
  one B-tree, and there is no index beside it.
- **A sample has no time of its own.** Its time is its batch's, `batches.end_ns`,
  found by the sequence: the PC's steady clock when the reply completed. It was
  the same number in every row before.
- **`batches`** is without a rowid too, keyed `(run, sequence)`.

`fields` holds `run, session, id, path, enumeration, scalar, width, endpoint`.
**A series is named by its full path** (DT-2, since version 6).
`path` is the series' path in the one path grammar, the text the Watchlist
names the row by and the live Plot keys its curve by: every group, the
endpoint, then the member, a name's own `/ . [ ] \` escaped -
`measure/Voltage`, `device/Config.Gain`, `demo/adc/channel1/Samples[3]`.
Trend keys a recorded curve by it (`RecordedTraces::pathOf`), so a curve of
the live Plot and its history are the same name. `fields.id`, `samples.field`
and the enum tables hold the series key: a whole Field's id, or the
Watchlist's key for a value inside a struct or array Field,
`endpoint | (1 + leaf ordinal) << 32` (its low word is `endpoint`). One
FieldRead may hold up to 32 values of one Field; operation 3 in `batches` is
one Field of a Batch (WL-6).

**Versions 1 to 6 are not read and not converted** (the owner, 22 December
2026: old projects and recordings are not supported). The reader answers such a
file with `HistoryResult::oldPaths` and the words "This recording is in an older
format and is not read or converted. Record again to see these values here.",
which Trend shows as they are. The writer refuses to add a run to it, naming the
file, and leaves it as it was: record in a new project, move the file away, or
remove it with **Clear recordings**, which knows recordings of every version. A
file of a newer version is refused too, and the message says to open it with
the version of the program that made it.

A session's event names why it began: `admission` when a device was admitted, `watchlist` when the Watchlist changed while recording
(no sample names a field its session lacks: a read that brings a value the
session does not declare begins the session of the list it was planned from. A
change that brings no new value, one removed say, begins its session only once the list
has stood still for a second: each session describes the whole list, up to 8,192
values, and values taken out one after another make one session, not one for
each. A change undone before the next read begins none). Of the lists that are
not recorded yet two are kept, however many edits come between two reads: the one
the read under way was sent for, and the newest. No other is ever read.
Two indexes serve the readers: `events_gap` over a run's gap events by sequence,
and `batch_end` over a session's batches by end time, from which every time range
is read. Every writer open makes them if they are missing.
The writer takes each field's width from its admission in memory rather than
asking the database for every sample.

**Units and ranges (CL-3, 13 December 2026).** The table
`field_limits(run, session, field, unit, low, high)` holds, for each
number the device declares a unit or a range for, the unit's text and the bounds
as two BLOBs of the field's width, little-endian like a sample, so a U64's bound
keeps every digit. They
are what the device declared when the session began; a device that changes them
makes another descriptor, so another session. A boolean or an enum has none. The
reader's Catalog carries them with each series, never a read of one series, and
refuses a bound of another width. The Trend shows only these, never the unit of
the device connected now. A run of a device that declares nothing shows none.

Keep the project on a local disk: the WAL and the lock files are not reliable in
a network folder ([PROJECTS.md](PROJECTS.md#format-and-ownership)).

A project may lie at any depth. On Windows the writer and the reader hand SQLite
the database as an extended-length path (`\\?\C:\...`, `\\?\UNC\server\...`) in
a URI that selects SQLite's `win32-longpath` VFS, and name the ownership lock the
same way; a plain path stops working once the database or a sidecar passes 260
characters, and QLockFile then leaves its lock behind. The project's own lock,
`.telemetry/project.lock`, is named the same way. Both spellings come from one
place, telemetry-ux's `Telemetry/Recording/LocalPath.hpp`, with the one check for linked path components. The
user still sees the plain path. RecordingHistoryCheck records twice into a
project whose root alone is past 260 characters and reads both runs back.

Runs, admissions, field definitions, request completions and samples have
separate identities. A field has its path and its native ID, scoped by run and
admission. A schema fingerprint is not a physical device ID.

Raw scalar/enum values are little-endian BLOBs of exactly 1, 2, 4 or 8 bytes.
U64/S64, NaN payloads and signed zero never pass through a plotting double.
Aggregate client/dispatch/endpoint/codec/value statuses and per-item status/value
statuses are stored separately. Missing values have NULL raw data, not zero.
Failed and drained completions retain their disposition; they are gaps for a
measurement plot even when their response contained bytes.

`enum_metadata` and `enum_labels` are keyed by run/session/Field.
Codes are exact declared-width little-endian BLOBs and names are copied before
crossing the worker boundary. Each Field has at most 256 labels of at most 256
UTF-16 code units; recording admission spends at most 4 MiB on optional label
copies, a quarter of what the description of a list may take, and marks a cut
dictionary incomplete. This is a label-copy budget,
not total recorder RAM. The bound of the description itself (16 MiB, below) also counts
retained vector/string/byte capacities. Aliases keep the first declared name.
The readonly reader bounds each dictionary and rejects corrupt widths,
ordinals, types and completion flags. It never refers to a live descriptor.

## Bounds and completion

**A list.** One session takes 8,192 values, a full Watchlist, and 16 MiB for what
describes them: paths, units, ranges, names of enums and the spare room of the lists that hold
them. The numbers are telemetry-ux's, in its `RecordingStore.hpp`; the program asks
the library how many of a list fit and repeats none of them.

**What waits for the disk** is bounded by the memory it holds, 32 MiB: some 30,000
completed requests, and one more reserved for the last. Up to that a pause of the
disk is only waited out: a disk that is slow for a while or spins up, or a program that holds
SQLite's own lock on the file (below). A program that locks bytes of the
file or of its `-wal` for itself, as Windows lets it, is no pause: the write
fails and the recording ends at once with *disk I/O error*, what was written before
it kept. How long that may be follows from the rate of the
requests and was measured on 24 and 25 December 2026, two or three times each (Windows 11,
an NVMe disk, the emulated device on the same computer, the file held by a second
connection, polling going on, other checks running beside some of them):

| Read | Requests a second | The queue holds | Empty again after a pause of 10 s |
| --- | --- | --- | --- |
| 2,048 values, interval 0 | 1,230 to 1,245 | 24 s | 2.0 to 2.3 s |
| 8,192 values, interval 100 ms | 530 to 620 | 49 to 57 s | 0.9 to 1.0 s |
| 1,024 values, interval 1 s | 33 | 15 min, by the rate | 0.1 s |

At the worst a recording holds these 32 MiB, one more description of a list while it is
written, and 16 MiB of the file's pages. The last column is what the writer's speed
decides: until Client 1.2.0 it fell to 500 to 850 requests a second for 2,048 values, fewer
than are read at full speed, so that the queue would never have emptied. It writes some
4,000 now ([why](https://github.com/shpegun60/telemetry-ux/blob/main/lib/recording/README.md)).

A storage that really cannot keep up fills the queue in the end. A full
queue retains the last request and requests a visible stop; it never overwrites an
older sample. The caller stops the next poll immediately. A fatal storage error
can still refuse a terminal frame and must be reported by the host.

**A file another program holds locked** is asked for again for 30 s, at the start
of each transaction, and then the recording stops. The time is
not the queue's: at a slow rate that would be a quarter of an hour in which nothing
is saved, all of it lost if the program ended. Opening the file waits 1 s, and 30 s
for a run that goes on after a lost connection. A run that stopped so, or by a full
disk, is opened again every ten seconds and goes on as one more session of the same
run, whose reason is `stopped:locked`, `stopped:full`, `stopped:readonly`,
`stopped:slow` or `stopped:disk`
([what a person sees](HISTORY.md#when-the-connection-breaks-off)).

From the first second on the status line and the Trend's tag say it: *Another program
holds the recording's file. It is tried again until 21:07:42.* A Stop waits as long for
its last transaction. The window stays usable meanwhile; another project can be opened,
or this one closed, when the recording has ended, and one asked for earlier is refused
with these words. Closing the window waits too: after a second it says how many
reads are in the file and what it waits for, and offers *Wait for it to end*, *Close
now* and *Cancel*. *Close now* gives the file one more second and loses what is not in it then.
When the 30 s pass and reads were lost, the window stays open and says which.

**Several things under way at once.** Closing may ask about a file being written to the device,
an answer the device owes, a document not saved, the project's file gone and the recording, one
after the other. Each is asked about once: what the user chose at one question stands until the
window has closed or stays open after all,
whatever has to be waited for in between, and it holds for that file, that answer and that
recording alone. *Cancel* at any of them takes all of it back, and the next time the
window is closed everything is asked again.

Accepted is distinct from committed. Transactions contain at most 1,024 frames and
commit as soon as nothing waits. WAL and `synchronous=FULL` are checked. Stop is requested
after accepted device work has drained, then acknowledges the final commit.
Destruction joins the storage worker; an OS-blocked filesystem is not a bounded
shutdown guarantee. A run ends by itself when the Watchlist is no longer read - the values the Plot reads
of its own are not recorded and do not count - and when a read once stopped before
every value was asked for. A run that ended by itself is reported with the UTC time of
its last committed read (`Progress::lastCommitted`), after the final commit and
not at the stop. Nothing is ever removed automatically: the user removes a
recording by file, or all of a project's with Clear recordings (below).

A failed SQL transaction reports accepted-but-uncommitted sequence ranges in
`RecordingStore::Progress`. This differs from a terminal response refused by
storage: the host keeps one original refused response available to copy and
requires explicit acknowledgement before starting again. The saved/accepted
counters and refused-response count describe different outcomes. Neither means
that a fatal filesystem error can retain every failed frame in memory.

## Readonly history

`HistoryReader` is the program's one reader of recordings (LP-1, slice 7). It
never refers to a provider, Session or device. App owns one and Trend reads
through it; the live Plot's scroll into this run's recording (LP-1's next
slice) is to read through the same one.

- **One worker thread**, started at the first query and kept until the reader
  goes. Queries run on it one at a time, in the order they were asked.
- **One readonly connection per database**, opened at its first query and
  reused by every later one: `QSQLITE_OPEN_READONLY`, `query_only`, a 1 s busy
  timeout, the extended-length name on Windows. Each query is its own read
  transaction, rolled back at its end, so it sees what was committed before it
  began and never holds a snapshot between queries.
- **The schema is checked once per connection**, and again only when the file's
  schema cookie, `user_version` or `application_id` changed since: three
  header reads per query instead of a dozen statements. A file replaced under
  the same name is noticed that way.
- **A connection is reused only for the file it opened**: the same project
  root, a `devices/<source>/recordings/<name>.sqlite` name, and the file still
  there (and, off Windows, the same device and inode). Anything else, and any
  failed query, closes it; the next query checks the path in full and opens
  afresh.
- **An unused connection closes after 5 s**, so a recording nobody looks at is
  not held open: Windows refuses to remove, rename or replace a file SQLite has
  open.
- **Consumers and lanes.** A query is asked for a consumer (a QObject on the
  owner thread) and a lane of its own, a curve say. A newer query on the same
  consumer and lane takes the place, and the turn, of one that has not started;
  the older one finishes `superseded` and `cancelled`. `cancel()` reaches one
  lane or all of a consumer's, queued or running (a running query stops at its
  next row). A result reaches its consumer through the consumer's own event
  queue, never after the consumer or the reader is gone.
- **`release(root, done)`** cancels every query under a project root, closes
  every connection there and then calls `done`; until `done` has returned no
  query under that root runs (they finish with "The project's recordings are
  being cleared."). Clear recordings removes the files from inside `done`.
- **Columns.** A range (RawRange, PlotRange, LatestPlot) can come back as three
  flat arrays, `HistoryColumns`: the time in monotonic ns, the plotted value
  (NaN for a gap or a value that cannot be plotted) and a flags byte (break,
  boundary, gap kind), the same rows in the same order as the points the same
  query returns in the Points shape. Trend asks for columns; a cursor query
  always answers with its one exact point. Exact bytes and statuses stay with
  the points.

`RecordingHistory` keeps its contract over this reader: one
outstanding query (`query()` returns 0 while busy), `changed()` then
`finished()`, a cancel up to the moment of delivery, the same refusal and
error messages. With no reader given it has one of its own.

Queries use a checked existing database under the current project; missing
files are not created. They validate application/schema identity and scalar
metadata.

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
matching rows. A catalogue lists at most 4,096 runs and sessions, whatever their size,
and at most 8,192 series of the newest of them, one session of a full Watchlist; it says
which sessions are whole. The values of another session are read by themselves, and a
value is found in every run by its path, 64 paths at most. Truncation and errors
are explicit. These are result/decoding bounds, not a constant-time guarantee
for SQLite's internal scans or a slow filesystem. The window asks for at most
2,048 historical points and adds at most one visual break per point.

A plot range's `detail` chooses what comes back. `Envelope`, the default, is
the above. `Every` returns every reading of a number too, with the gap events:
the Trend's full read of a value or of a zoomed view. `Changes` returns a
state's readings that differ from the one before them, and the range's last:
a long run's lane. Its continuation resumes after the last row read, kept or
not, so a long run of one state does not make every page read it again.

`RecordedTraces` (TR-2) reads the Trend through that reader, one consumer
with three lanes a curve - the whole value, the zoomed view, the run's newest
readings - so a newer read on a lane takes the place of the older one.
Generations and tickets reject old results. Follow reads what was committed
since the last read every 500 ms while this program writes the run shown; it
neither starts Watch nor creates another device FIFO. Opening a project reads
the saved Trend again with nothing followed until a run is written.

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

## Clearing recordings

`ProjectRecordings` owns **Clear recordings** (File menu and command palette;
the window's journey is in [Watch history](HISTORY.md#clear-recordings)).

- `survey()` lists the open project's recordings for the question: every
  `devices/<source>/recordings/<name>.sqlite` (the reader's naming rule, links
  refused) whose `application_id` is the recording format's, with its runs
  counted and its size on disk (database and sidecars). Other `.sqlite` files
  there are counted apart and stay. Each file is read through a readonly
  connection of its own, closed before `survey()` returns.
- `clear(root)` refuses while this program records (it never stops a
  recording), and when the project changed since the question. Otherwise Trend
  lets its database go and `HistoryReader::release` closes every connection
  under the project; the files are removed in `release`'s callback, while no
  query there can run.
- For each recording: its writer's lock (`<name>.sqlite.lock`, under the
  extended-length name RecordingStore takes it by) is taken first, so no
  recorder opens the file meanwhile; a lock already held means another program
  is writing it, and it stays. The database is removed first: if anything else
  holds it open, Windows refuses and nothing of it is touched. Then its `-wal`,
  `-shm` and `-journal`, then the lock; an emptied `recordings` folder and its
  emptied source folder go too.
- WatchRecording forgets the last run's path and counters when its file was
  removed (`RecordingStore::reset`), so Trend no longer reports a run that is
  gone.

## Reading cost

The tables of November 2026 below were measured on the format before version 7,
whose samples had the index `sample_time`; they show what the persistent reader
and the Trend changed, not today's times.

`telemetry-history-measure` (tests/recording/HistoryMeasure.cpp) records N curves through
RecordingStore, opens them in the production RecordedTraces and window, keeps a
live tail coming and measures Follow: each refresh's wall time, the GUI
thread's busy time (every event it delivers, timed) and the process's
processor time. With `--digest` it also hashes every field of 76 reader
results over a fixed recording, so two builds can be shown to read the same.

Measured on 15 November 2026 on the development PC (Windows 11, Qt 6.12.0
MinGW, Release; SQLite 3.53.4 as Qt bundles it), 16 F64 curves in the
production window, Follow on, the live tail still being written. "Reader only"
is the persistent reader with the old SQL, built to tell its share from the
SQL's. Medians, with p95 in brackets.

| | origin/main | reader only | this reader |
| --- | --- | --- | --- |
| 10 Hz, 60 s recorded: a refresh, wall | 128 (199) ms | 60 (68) ms | 25 (29) ms |
| ... GUI thread per refresh | 14.7 ms | 7.0 ms | 7.8 ms |
| ... processor per refresh | 124 ms | 72 ms | 42 ms |
| ... the process, of one core | 24.8 % | 14.4 % | 8.4 % |
| 100 Hz, 10 s recorded, then 60 s: a refresh, wall | 4,097 (6,860) ms | 3,284 (8,665) ms | 107 (139) ms |
| ... GUI thread per refresh | 75 ms | 61 ms | 55 ms |
| ... processor per refresh | 5,371 ms | 5,041 ms | 160 ms |
| ... the process, of one core | 107 % | 109 % | 32 % |
| 16 whole ranges of 1,000 rows each (adding the 16th curve) | not measured | 1,020 ms | 268 ms |

- **Where the time went.** Before, every curve of every refresh started a
  thread, opened a connection and checked the schema: about half of a 10 Hz
  refresh. At 100 Hz the SQL dominated: a page's gap lookup asked, for every
  batch in range, whether the batch had a row of the series, through
  `sample_time`'s (run, session, field) prefix - every sample of the series. A
  page cost batches x samples, so a refresh grew with the recording: 4 s after
  10 s of recording, and a view of 16 curves opened on a 10-minute recording
  did not get past its third curve in a minute. The lookup now asks only for
  a batch with a recorded gap, through the primary key (run, sequence); and a
  page holds 4,096 rows instead of 256, because each page sorts the range's
  remaining rows (16 whole ranges of 6,000 rows: 3.2 s at 256, 0.5 s at 4,096).
- **During Follow the reader opened no connection, ran no schema check and
  started no thread**: 16 queries per refresh on one connection (`queries`,
  `connectionsOpened`, `schemaChecks`, `threadsStarted` in the tool's output).
- **The same results.** The digest of 76 reader results (every field of every
  point, series and continuation) is `653ef2c6...4d4` from origin/main and from
  this reader.
- **What is left is the GUI thread.** At 100 Hz each refresh publishes about
  16,000 points, one QVariantMap each, and QML walks them: 55 ms of the GUI
  thread a refresh, 12 % of it at two refreshes a second; 136 ms a refresh on
  a 10-minute recording (not explained). That was HistoryView's and
  HistoryPlot's; TR-2 below replaced both.
- **Long ranges are still slow.** 16 whole ranges of 60,000 rows each take
  21 s: each page still sorts what remains of the range. That is TR-3's work
  (rollups, deferred), not Follow's: Follow of the same recording refreshes in
  262 (305) ms.

### The Trend on TracePlot (TR-2)

Measured on 15 November 2026 on the same PC, same tool and build type: 16 F64
curves in the production window, a backlog of 600 s, Follow on, the live tail
still being written; medians with p95 in brackets. "Before" is origin/main
(HistoryView and the Qt Graphs plot, following the last 10 s); "after" is
RecordedTraces and TracePlot, following the last 10 s as before and the whole
run, the new default. A refresh is, before, from the view turning busy to the
plot published to QML and, after, from the Follow tick asking to every curve's
readings in the traces; both include the event that hands them to the view.

| | before, last 10 s | after, last 10 s | after, the whole run |
| --- | --- | --- | --- |
| 10 Hz: a refresh, wall | 34.4 (65.3) ms | 11.5 (12.4) ms | 11.9 (17.8) ms |
| ... GUI thread per refresh | 10.3 (20.5) ms | 2.4 (3.2) ms | 2.3 (4.7) ms |
| ... GUI thread busy | 2.5 % | 4.1 % | 2.4 % |
| ... the process, of one core | 10.3 % | 12.7 % | 6.2 % |
| 100 Hz: a refresh, wall | 230 (269) ms | 13.8 (187) ms | 27.2 (30.9) ms |
| ... GUI thread per refresh | 128 (144) ms | 2.2 (158) ms | 4.1 (10.8) ms |
| ... GUI thread busy | 23.1 % | 21.1 % | 9.5 % |
| ... the process, of one core | 56.2 % | 45.8 % | 28.0 % |
| 16 curves read whole, 10 Hz (6,000 readings each) | 0.75 s | 1.1 s | 1.1 s |
| ... 100 Hz (60,000 readings each) | 20.7 s | 16.9 s | 16.9 s |

- **What changed.** A refresh reads each curve's readings after its newest
  and appends them to the traces; nothing is published as a QVariantMap per
  point, and nothing already drawn is copied again.
- **What the GUI thread still spends** is the drawing: at 100 Hz on the last
  10 s every curve is drawn as its readings, an antialiased line of about
  1,000 points, and those paints are the p95. On the whole run the curves are
  drawn per pixel as filled bars; drawn as a stroked line through each column
  (as TracePlot did before this change) one paint of these 16 curves took
  2.2 s and held the GUI thread whole.
- **Reading whole is the reader's cost**: 16,384 readings a value is read in
  full, more as 2,048 buckets; the 100 Hz values are buckets, read in pages
  that each sort what is left of the range (TR-3).


## Checks

telemetry-ux's `tests/recording` holds the store and the reader, in its CI with both
compilers and the sanitizers. The store's check covers exact values, equal consecutive values,
separate item/value statuses, two admissions, borrowed backing overwritten after
submission, bounded backpressure, SQL lock/refusal, transaction rollback,
reopening an unclean run, path/schema refusal and owner destruction.

The reader's check covers raw ranges, extrema, gaps, exact
cursor values, bounded continuation, WAL visibility, cancelled and obsolete
results, missing/schema refusals and owner destruction. For the persistent
reader it also checks: one thread and one connection across 60 queries, with
one schema check and a second after the schema changed; a file that stops
being a recording refused at once and its connection closed; an idle
connection closed and the file renameable; superseding in place on one lane,
a cancel reaching one lane, a consumer gone never called; columns equal to
points, row by row, for every range mode, numeric and categorical; `release()`
(done never inside the call, the file renameable inside it, a query there
refused, one asked just before cancelled); and in a project past MAX_PATH,
every file of the recording removable once released.
`telemetry-watch-recording-checks` uses a real localhost TCP device and checks
startup refusal, Stop/disconnect after accepted work and storage refusal with
an original response retained; that an end nobody asked for says its reason and
the time of the last read in the file, held against the file itself; that a full
Watchlist of 8,192 values is recorded, and a list whose names are too long refused in
true numbers; that polling at full speed outlives a second connection that holds
the file for 3 s; that a Watchlist changed eleven times between two reads, thirty
times over, loses no recording; the sentence for each condition Start lacks; and
Clear recordings: the survey, the refusal
while recording (the recording carries on), a question about another project
refused, another writer's recording kept and named, every file of a cleared
recording gone with Trend and the reader holding nothing, the next run in a new
file, and the same past MAX_PATH. `telemetry-history-view-checks` covers the
readonly presentation and project boundary. The native window option
`--recording-window-check` covers project choice, cancellation, chosen Fields,
Start/Stop and Close/drain, and Clear recordings through its action and
dialog: the question's words, Cancel, the destructive button, the files gone,
Trend empty, and the refusal while recording.

These host checks do not establish physical hardware, power-loss, disk-full or
long-duration throughput qualification. Exact counts and final aggregate
results belong to the receipt of the tested executable.
