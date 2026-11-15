# Watch history

Watch history belongs to the open project. It keeps exact values returned by
explicit Watch reads, together with their source, session, schema and statuses.
Trend reads that saved history; it does not need a connected device.

## Record and stop

1. Connect, find Fields in Device tree and add them to Watchlist.
2. Choose **Start polling**, or **F5** for one Watch cycle. Without a project,
   choose a project in **Open a project first** (a recent one, **New project…**
   or **Open project…**). Cancel sends no read. A
   new project preserves the Fields already chosen for that explicit start.
3. Recording metadata is committed before Watch starts. ReadMany portions and
   Individual reads use the same existing provider and FIFO. Only terminal
   Watch results are recorded; this does not record unrelated Details reads,
   writes, Commands or Services.
4. **Stop** prevents the next poll. An accepted read still completes or drains,
   then storage flushes. Changing projects waits until both have finished.
   Normal window close follows the same drain-and-save sequence.

Each explicit start creates a new run. Disconnect or admission change ends that
run. Reconnecting, reopening a project or inspecting history never restarts it.
The PC stores completion UTC and monotonic time; these are not timestamps from
the device or a guarantee that Fields were measured simultaneously.

The normal path is `devices/source_<token>/recordings/history.sqlite` inside
the project. A reported device identity can reuse that source database; without
one, a connection-local identity prevents unrelated connections being treated
as the same device. A schema fingerprint alone is never a device identity.
The recording folder and downloaded-device-file folder serve different purposes.
SQLite may keep WAL/SHM sidecars beside the database; keep them together and
back up the closed project rather than copying an active database file alone.

## Inspect a run

Open **Trend**, choose a recorded Field, and add it to the graph. Up to 16
series from the same recorded run and session can share the graph. An
existing history database can also be opened from **Files > Project**. The
selected local database, series, colors, display transforms, visibility and focused series can be
saved with the project. Reopening restores them with **Follow latest** off;
no device request is issued. Earlier single-series project state remains
readable. Invalid or missing series are reported rather than rebound to a
different catalog row.

Each legend entry keeps its color when another series is removed. Use its
checkbox to hide or show the curve, its name to focus its readout, and its
remove button to remove it from this view. Focusing a hidden series does not
unhide it. Hiding every series is allowed and pauses curve queries.

Click a curve's color marker to open **Curve settings**. Choose a color and,
if needed, a finite multiplier `k` and offset `b`: the graph displays
`y = k * recorded value + b`. **Apply** commits these settings together;
**Cancel** leaves the curve unchanged. The legend keeps a transform indicator
and the axis says **Display value** when a visible curve is transformed.
Negative and zero multipliers are allowed. An overflowing derived value is
shown as a gap, never infinity on the axis. Transformations use plotting
precision: they do not make an unsafe U64/S64 plottable. Exact raw values and
bytes remain available in the cursor and unchanged in SQLite. Settings do not
send a device request or rewrite the recording.

- **Wheel**, **+** and **−** zoom the time axis; dragging pans it. The arrow
  keys pan while the graph has focus. **Fit** or **Home** shows the full range.
- **Follow latest** reads newly committed data every 500 ms. Zooming or panning
  pauses it so incoming data does not move the range being inspected.
- Hover to find each numeric series' nearest stored sample. Boolean and enum
  curves use the last received sample at or before the cursor, so a future
  state is never shown early. Each readout has
  its own sample time and status: the crosshair does not imply simultaneous
  measurements. Text comes from raw storage, not rounded plot coordinates.
  Time is shown relative to the run's PC monotonic origin.
- A failed, unavailable or drained reading stays a gap. Separate runs and
  sessions are separate choices; the graph does not join them into one line.
- U64/S64 values outside the conservative ±(2^53 − 1) plotting range, NaNs,
  infinities and invalid booleans are not drawn as ordinary values. Their
  original bytes and statuses remain available to the cursor reader. Finite
  extreme values may use a labelled scale for the graph; raw values remain
  unchanged.

Curves share one linear Y axis and the same display scale. There is no
automatic normalization or implied unit conversion; the explicit per-curve
transform is a presentation setting. Fields with very different
ranges may be easier to inspect separately. A common Follow window ends at the
latest sample among visible series; an older curve is not shifted to match it.

Boolean and enum curves are marked **Step**. Their code is held between
received samples, with a vertical change at the next observation and a break
at a recorded failure. This is a display convention; transitions between
device reads are unknown. Bool text includes `false (0)` or `true (1)`.
New recordings freeze enum names and exact codes for their recorded session;
unknown codes stay numeric. A bounded or older dictionary explicitly says
**name unavailable** rather than borrowing names from a connected device.
Display transforms still act on numeric codes; they never rename a transformed
code as a different state. The original name/code and bytes stay in the readout.

Numeric curves display a bounded first/minimum/maximum/last envelope. It preserves
visible extrema and breaks rather than loading the entire database into QML.
Categorical curves retain the bounded sequence of observations instead: an
extrema envelope could silently discard a non-extreme enum state.
An explicit truncation or query error is shown; a successful smaller result
does not imply that the complete historical range was returned.

Each curve has at most 4096 published observation/gap points; the 16-series
view has at most 65,536. Step rendering adds display-only corners, at most
8191 vertices per curve or 131,056 across 16 curves. Corners are not stored
samples and never supply cursor values. The reader executes one query at a time,
on one worker thread with one connection per recording, and Trend publishes a
complete staged update, so a failed curve query cannot combine new results with
old results from other curves. Follow's 500 ms interval is a
requested refresh period, not a guaranteed completion time. Zoom, pan and
cursor changes coalesce while the current query completes.

The Qt renderer owns a fixed pool of 16 line/scatter pairs. Inactive line
slots contain gap-only geometry, which is not a recorded sample and does not
count towards displayed points. This avoids Qt Graphs 6.12 clearing another
curve's reused path when an attached line becomes empty, without repeated
series creation/removal during polling or visibility changes.

## Storage trouble

Saved and accepted are different counters. Stop waits for accepted results to
be saved or explicitly reported failed. If storage cannot keep up, recording
stops visibly rather than overwriting old values. A refused terminal response
is kept for **Copy unsaved response**; a new recording requires an explicit
**Discard unsaved response** acknowledgement. Copy it first if it is needed.

A fatal SQL transaction can also fail already accepted frames. Its failed
sequence range and the saved/accepted counters are distinct from the refused
response count. The application does not promise to retain every failed frame
in RAM after a filesystem error. There is no automatic retry of device work.

Storage grows until the user removes recordings; there is no automatic
retention, unlimited-disk guarantee, Grafana adapter or history export in this
slice. The owned raw database remains the source of truth; see
[Recording storage](RECORDING_STORAGE.md)
for worker, queue and query bounds.

## Clear recordings

Recordings are never removed automatically. The user removes them, a file at a
time from the file manager, or every recording of the open project with
**File > Clear recordings…** (also in the command palette, under Project).

- It asks first, saying what goes and how much: "Deletes 3 runs in 1 recording
  file, 12.4 MB on disk." **Cancel** has the focus, so Enter keeps them; the
  destructive button reads **Clear recordings**. Afterwards the dialog says
  what was cleared, and the Log keeps the same sentence.
- **While recording it refuses, with the reason**: "Recording is in progress.
  Stop it first: clearing never stops a recording." It does not offer to stop:
  the run being recorded is the newest data, and a command that deletes should
  not also end an acquisition. Stop, then clear.
- What goes: every `devices/<source>/recordings/<name>.sqlite` with the
  recording format's identity, its `-wal`, `-shm` and `-journal` sidecars and
  its lock, and a recordings folder left empty. Another `.sqlite` file in a
  recordings folder is not a recording and stays; the question says so. A
  recording another program is still writing (its lock held) stays, and the
  result names it.
- Before a file is touched, Trend lets the recording go and the reader closes
  its connections to the project, so nothing of this program holds the file or
  a lock on it (Windows refuses to remove an open file). Trend then shows no
  earlier runs until the next recording, and Trend's "Last recording" line,
  which counted the removed run, is cleared.
- A project that saved a Trend view of a removed recording reports it missing
  when it is reopened; nothing is recreated.
