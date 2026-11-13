# Watch history

Watch history belongs to the open project. It keeps exact values returned by
explicit Watch reads, together with their source, session, schema and statuses.
Trend reads that saved history; it does not need a connected device.

## Record and stop

1. Connect, find Fields in Device tree and add them to Watchlist.
2. Choose **Start polling**, or **F5** for one Watch cycle. Without a project,
   choose **New project** or **Open project** first. Cancel sends no read. A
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

Open **Trend**, choose a recorded Field, and inspect its saved samples. An
existing history database can also be opened from **Files > Project**. The
selected local database and series can be saved with the project. Reopening
restores them with **Follow latest** off; no device request is issued.

- **Wheel**, **+** and **−** zoom the time axis; dragging pans it. The arrow
  keys pan while the graph has focus. **Fit** or **Home** shows the full range.
- **Follow latest** reads newly committed data every 500 ms. Zooming or panning
  pauses it so incoming data does not move the range being inspected.
- Hover to find the nearest stored sample. Its text comes from raw storage,
  not a rounded point on the graph. Time is shown relative to the run's PC
  monotonic origin.
- A failed, unavailable or drained reading stays a gap. Separate runs and
  sessions are separate choices; the graph does not join them into one line.
- U64/S64 values outside the conservative ±(2^53 − 1) plotting range, NaNs,
  infinities and invalid booleans are not drawn as ordinary values. Their
  original bytes and statuses remain available to the cursor reader. Finite
  extreme values may use a labelled scale for the graph; raw values remain
  unchanged.

The graph displays a bounded first/minimum/maximum/last envelope. It preserves
visible extrema and breaks rather than loading the entire database into QML.
An explicit truncation or query error is shown; a successful smaller result
does not imply that the complete historical range was returned.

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

Storage grows until the user manages the closed project; there is no automatic
retention, unlimited-disk guarantee, Grafana adapter or history export in this
slice. The current Trend shows one selected historical series. The owned raw
database remains the source of truth; see [Recording storage](RECORDING_STORAGE.md)
for worker, queue and query bounds.
