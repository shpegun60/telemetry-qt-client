# Trend and the live Plot: time, ranges and data

14 November 2026. The owner asked how Trend shows time, for readable labels
(milliseconds, no dates when looking at now), for range presets (from the
run's start, the last hour, 24 hours, 7 days), for analysing long periods
without lifting the whole archive while "now" is never thinned, and whether
"what is now" and "what was" should be two views. The designer
(`qt-ui-design`, `frontend-design`) and the architect answered; this records
their designs and the owner's choices. Slices: TR-2, TR-3, LP-1, RT-1 in
[ROADMAP.md](ROADMAP.md).

## The owner's choices

- **Two separate docks**: a live **Plot** (what the Watchlist receives now,
  from memory, raw, no project needed) and **Trend** (the recorded history).
  Both designers' option A; the architect proposed two tabs in one dock, the
  owner chose separate docks (a new dock resets saved layouts once).
- **Curves are added by hand** in both, never picked up automatically.
- **Each read is stamped when the PC receives it**; no device time (S3-B
  dropped).
- **Looking at now is never thinned**; long ranges draw per-pixel min/max.
- **Thinning the archive itself** is a project's choice, off by default, N
  days the owner's (RT-1).

## The designer

### Time on the axis, presets and the cursor
The facts: each read carries one PC receive time, monotonic for X and UTC for the clock. There is no device time. Say this once, in the axis title's tooltip: "Time the PC received each reading (local time, UTC+01:00)".

**Range presets.** Segmented buttons sit in the plot header beside zoom out and zoom in: `All | 1 h | 24 h | 7 d`. The tooltips and accessible names are "Whole run", "Last hour", "Last 24 hours" and "Last 7 days". Each segment is `Type.controlHeight` high with `Type.caption` text. The active segment is `stateSelected` with `textPrimary`, like Values | Hex; the others are flat in `textSecondary`. "All" replaces the Fit pictogram, and Home still selects it. The row needs about 200 px, so it fits at 320 px. Below 300 px it becomes a combo as wide as "Last 24 h ▾".
- A "Last" preset is a window of fixed span ending at the newest sample, and choosing one turns Follow latest on, so the window slides as samples arrive. Before the run's start the window stays empty and labelled; the span never shrinks, so the scale holds still while the window follows. For a closed recording, "now" means its last sample.
- "All" keeps Follow latest as it is. With it on, the right edge grows with the run.
- Zoom and pan work from any preset. Either one clears the mark (no segment shows as active) and pauses Follow latest, as now. Turning Follow latest back on restores the last preset's span, ending at the newest sample.
- The preset sets the axis: All uses time from run start; 1 h, 24 h and 7 d use time of day ("last" is anchored to now, and 168:00:00 is unreadable). The axis title is a flat button with "▾" that opens a two-item menu: "Time from run start" and "Time of day" (TR-2's switch). It costs no header width at 320 px. A manual choice holds until the next preset is pressed.

**Axis labels.** The format goes in the title once; the labels are bare. Labels use `Type.caption`, `Type.fixedFamily` (so digits do not jitter while following) and `textSecondary`. They are spaced at least 85 px apart, which gives 3-4 labels at 320 px. In QtGraphs 6.12, set `ValueAxis.labelDelegate` to a Label with `property string text` and format `parseFloat(text)`.
| View | Title | Labels |
|---|---|---|
| From start, right edge < 60 s | Time from run start (s) | 0 10 20 |
| From start, < 1 h | Time from run start (m:ss) | 0:00 0:30 1:00 |
| From start, ≥ 1 h | Time from run start (h:mm:ss) | 1:10:00 1:10:30 (hours run past 24) |
| 1 h | Time of day · 14 Nov 2026 | 14:10 14:20 (HH:mm; HH:mm:ss once the step is under 1 min) |
| 24 h | Time of day · 14 Nov 2026 | 18:00 00:00 06:00; the first tick of a new day adds "15 Nov" on a second line (`textMuted`) |
| 7 d | Time of day · 9-15 Nov 2026 | Mon 10, Tue 11 (ddd d, locale day names); 12:00 ticks only above 600 px |
- Steps come from the clock ladder: 1, 2, 5, 10, 15 or 30 s; 1, 2, 5, 10, 15 or 30 min; 1, 3, 6 or 12 h; 1 d. Below 1 s, use 1-2-5, and only then show decimals: as many as the step needs, at most 3 ("1:10:31.25").
- The format is fixed for a view and follows its right edge, so one axis never mixes forms.
- Time-of-day ticks fall on whole clock times: tickAnchor is the seconds from run start to the local midnight before it. Each tick is converted from UTC to local time, so a daylight-saving change shows in the labels, not in the curve. Midnight gets a 1 px `outlineVariant` line across the full plot height.

**Cursor.** The time goes where the eye is: a chip under the X axis, centred on the crosshair and kept inside the plot. It shows the snapped sample's time in the axis format with 3 decimals, such as "1:10:31.250" or "14:20:31.250". The chip uses `Theme.surface`, a 1 px `outline` border, `Type.radius`, `Type.chipHeight` height and `Type.caption` `fixedFamily` `textPrimary` text. The readout line above the curve rows keeps only the other clock, with no "t =" and no "s": "12:04:31.250" on a from-start axis and "+1:10:31.250" on a time-of-day axis. That is 12-13 characters where there are 24 today, and the line reads the same at 320 px. The chip's accessible name is "1 hour 10 minutes 31.25 seconds from run start, 12:04:31".

### One Trend or two views
**Option A: a live Plot and a Trend.**
- *Place.* Measure puts Plot in today's Trend slot, with Trend as a tab behind it ("Plot | Trend") and the Watchlist below. Diagnose puts Trend in that slot (history is what a diagnosis asks for), and Plot opens from the View menu. Files has neither.
- *Curves.* The Plot needs no add step: it draws every watched numeric Field, at most 8, so ticking a box in the Device tree is enough. Its legend chips hide a curve, and the Watchlist row menu has "Hide in Plot". Trend keeps its recorded-Field combo and Add, and also takes curves from the Plot (see the path below).
- *Axis.* Plot shows only the last 10 minutes that the Watchlist received, held in memory: raw points, no database, no project, no presets. The view opens at 60 s. The zoom pictograms set the span from 10 s to 10 min, and Hold (H, as in values.bin) freezes the picture while reads continue. The title is "Time before now (s)" with labels "−60 −45 −30 −15 now"; above 2 min it becomes "(m:ss)" with "−5:00 … now". The labels use section 4's tokens.
- *Cursor.* The axis chip shows the time of day, "12:04:31.250". It is stable while the curve slides, and it is what a person writes down. The readout line shows "12.4 s ago". The crosshair stays on its sample and travels left with it.
- *Stopped.* When polling stops, the axis freezes: "now" becomes "12:05:10", and a caption in `textSecondary` reads "Polling stopped at 12:05:10".
- *Empty states.* Plot with nothing watched: "Tick Fields in the Device tree to plot them." Watched but not polling: "Start the Watchlist to plot what it reads." with a neutral Start button. Only non-numeric Fields watched: "Only numbers are plotted; the watched Fields are text or structs." Trend: "Nothing recorded yet. Polling the Watchlist records it." Files-only: "No telemetry on this device." only.
- *From now to yesterday.* Press Hold and put the crosshair on the odd spot. Then press the Plot's "Open in Trend" pictogram (ToolIcon, tooltip "Open these curves in Trend"). Trend opens with the same Fields in the same colours, preset 24 h, the crosshair at 12:04:31.250 and a 1 px `info` marker line there. From there, 7 d is one press. That is 2 steps. If the Field has no history yet: "measure/Voltage is recorded only while polled; its history starts at 12:00:03."
- *320-480 px.* The Plot header is Hold plus two pictograms (about 100 px), and the legend wraps. The Trend header is the presets plus zoom (about 200 px).

**Option B: one Trend with live following**, as section 4 designs it.
- *Place.* Trend sits in the central slot in both Measure and Diagnose.
- *Curves.* They come from the recording, through the combo or a Watchlist row's "Show in Trend".
- *Live view.* It is 1 h with Follow latest on, and its axis is time of day.
- *From now to yesterday.* Press 24 h: 1 step, and it is the same curve by construction.
- *The cost.* Live data arrives at the database's commit cadence, which is why the Trend has a Refresh button. The empty state has to explain both polling and recordings. Nothing is plotted without a recording. The header has to fit presets, Follow latest, Refresh and the axis menu at 320 px. This is the mixing the owner names.

**Recommendation: A.** Each view answers one question from one source: memory for "is it moving now", the database for "how was it over a day". Each header fits 320 px. The Plot works before any project exists. A keeps what makes the two feel like one tool: the same legend chip, the same colour for a Field in both views, the same cursor chip and the same label rules. "Open in Trend" keeps the path from now to yesterday at 2 steps.

**What changes in section 4 with A.**
- The Trend drops Refresh: it updates when the recorder commits. Follow latest stays, but only for a recording still being written.
- The Trend loses "Open Watchlist" and the "polling records it" footer, and keeps one empty sentence.
- "Open in Trend" carries a time: it selects 24 h, places the crosshair and draws the `info` marker. A Trend opened this way shows "24 h" as the active preset.
- Spans of seconds to a few minutes leave the Trend for the Plot. The Trend keeps zoom and decimals for close looks at the past.

## The architect

### 0. Split a live Plot from the recorded Trend? (the owner's question)
**Recommendation:** yes, split the data sources and keep one drawing. Choose option A below and present it as two
tabs, **Live | Recorded**, inside the existing Trend dock.

**A. Two views.**
- **Live Plot.** A new UX `LiveTraces` (C++) keeps a ring per curve, at most 16 curves, holding the last N minutes and
  at most M points.
  - It is fed by `DynamicConfiguratorProvider::watchCompleted(WatchFrame)`, the Watchlist's completion observer
    (DynamicWatchlist.cpp:592), which also feeds WatchRecording::capture.
  - Times are exact: `completed.monotonicNs` and `utcMs` per frame. Values are decoded from the frame's owned bits
    and type, using RecordingHistory's `plottable()` rules moved into UX so both views decode alike.
  - It needs no database and no project, and never thins below the rule's threshold.
  - It replaces the library's TrendPanel/TrendHistory: a Canvas, one Field, 512 points sampled from the Watchlist
    model's text and stamped at model-update time rather than the reply's time. Their tests are rewritten:
    qml_layout Trend, qml_package TrendInstalled, dynamic_watchlist, qt_connection.
- **Trend.** HistoryView and RecordingHistory in the client, recorded history only: presets, level of detail, the
  sections below.
- **Cost.**
  - New: LiveTraces plus its tests.
  - The largest piece: HistoryPlot.qml (878 lines, client) moves into UX as a shared `TracePlot.qml` with the
    designer's axis, labels and cursor (final_design.md §4), so the two never drift apart. UX then depends on QtGraphs.
  - In return, the Live/Follow state machine leaves HistoryView.
- **No project:** Live works; Recorded says "Open a project to record".
- **From live to history:** a Live curve's "Open in Trend" finds the series by **path** - the full path the Watchlist
  and the live Plot name it by (`group/…/endpoint.member[i]`, DT-2), type and session
  fingerprint in the run WatchRecording is writing. It opens at "Last 1 h" with
  Follow on. When nothing is recording, it offers Record, which needs a project.
- **Repositories:** LiveTraces, TracePlot and the value decoding go in UX. HistoryView, RecordingHistory,
  RecordingStore, WatchRecording and the docks stay in the client.

**B. One Trend with a live mode.**
- **Cost:** the incremental SQL tail (§1) plus presets, all inside HistoryView, which is already 1244 lines of
  intents, cursor and staging.
- **No project:** nothing live at all, because live then means recorded.
- **Moving a curve:** nothing to move, since it is all one view.
- **Repositories:** client only.
- **Logic:** live and history stay mixed, as the owner fears.

**Risks of A.**
1. "Now" has two meanings. Live shows replies as **received**, and Trend shows rows as **recorded** (committed). Under
   backpressure they differ, so label each.
2. A new dock name would make every saved layout fail `preflight` (WorkspaceState.cpp:110-121) and fall back to
   defaults once. Tabs inside the Trend dock avoid that.
3. Memory: bound by time and points (for example 10 min and 65,536 points × 16 curves ≈ 16 MB at most).
4. A reconnect with another fingerprint clears Live curves, as it revalidates the Watchlist rows.

Trend still needs §1's tail, so a recording that is running can be followed. Live does not replace it.

### Rule (the owner, 2026-11-14): looking at now is never thinned
- Thinning applies only past a fixed density; below it, every curve draws its raw points, including the Live tail
  and every short window.
- **Threshold:** a curve draws raw while its sample rows in the visible range are at most **2 × the plot's width in
  device pixels** (with buckets capped at 1024, that is 2048 rows). Above that it draws one bucket per pixel holding
  first, min, max and last, so no peak is lost.
- Zooming back to that density shows raw points again.
- **The cursor's exact value always comes from raw rows** (Nearest/AtOrBefore over `batch_end` and the samples' key), never
  from a bucket.
- **The decision is per curve, and the raw read is the probe.** Read raw with `LIMIT 2·width + 1` and keyset paging.
  If the limit is not reached, draw what came back, so the decision costs nothing extra. If it is reached, drop the
  rows and read the range bucketed: from rollups where the run has them, otherwise with the C++ envelope.
- While following, add hysteresis so a curve does not flicker at the boundary: switch to buckets above 2.0×, back to
  raw below 1.5×.

### 1. Trend following a running recording ("Last 1 h", Follow latest)
- **Read the tail from SQL, not from the recorder's memory** (the Live tab of §0 is the in-memory view). This keeps one source of truth: only committed rows are
  shown, a closed or other-process recording behaves the same, and nothing diverges under backpressure. The cost is
  one commit of latency: the writer commits whenever its queue is empty, or every 64 frames.
- **Fill once, then append.**
  - The first read fills the window. Each 500 ms tick then reads only rows after the curve's last key
    `(mono_ns, sequence, ordinal)`.
  - Samples and gap rows come through `batch_end(run,session,end_ns)` with `end_ns > last`, and each batch's sample
    by its key `(run,session,field,sequence)` (recording version 7: a sample has no time of its own).
  - Cost per tick is O(new rows), about rate × 0.5 s per curve. Cap a tick at 2·width rows per curve; past that the
    rule above switches the curve to buckets.
- **Buffer:** per curve, a ring of pixel buckets aligned to absolute time (`floor((t - origin) / width)`), or the raw
  points below the threshold. A slide drops whole buckets, so no window is ever re-read. Only a change of span or
  plot width refills.
- **One reader worker per open database** holds one connection and one read transaction per tick for all curves.
  Until LP-1's slice 7 that work was 16 threads, 16 connections and 16 schema checks per tick. Since then one
  `HistoryReader` (one thread, one connection per database, the schema checked once) serves every curve, a newer
  query on a curve's lane replaces an older one not yet started, and ranges come back as three arrays
  ([RECORDING_STORAGE.md](RECORDING_STORAGE.md#readonly-history)). Each curve is still its own read transaction.
- **The gap rows' lookup was quadratic** (the format before version 7). SQLite 3.53 (Qt 6.12's) asked "has this batch a row of the series?" for
  every batch in range, through `sample_time`'s (run, session, field) prefix - every sample of the series - so a
  page cost batches x samples and Follow slowed as the recording grew. It now asks only for a batch with a gap
  event, by the primary key (run, sequence). The measured cost is in
  [RECORDING_STORAGE.md](RECORDING_STORAGE.md#reading-cost).

### 2. Long ranges (24 h, 7 d, All): level of detail
- **Below about 1e6 rows per cycle**, the C++ envelope over raw rows is correct and needs no schema change. At 1 Hz,
  that covers 24 h × 16 curves.
- **Beyond that, the recorder writes rollups.**
  - Table: `rollup(run,session,field,level,bucket, n, n_plot, lo REAL, hi REAL, first_ns, last_ns, last_raw BLOB,
    changes, gaps)` with PK (run,session,field,level,bucket), WITHOUT ROWID.
  - Levels: 1 min and 1 h, plus 1 s only for Fields polled faster than 1 Hz; at 1 Hz the 1 s level would only copy raw.
  - Write them on the writer thread. Keep the open buckets in memory and UPSERT them in the same transaction as the
    raw rows, so rollups always match the committed raw. Mark completion in `rollup_runs(run, through_seq, complete)`.
- **No version bump for rollups.**
  - These are additive tables. Older readers check only the tables they know (RecordingHistory.cpp:92-120), and
    older writers only append new runs.
  - The new reader uses rollups only for runs marked complete and otherwise falls back to the raw envelope. Runs
    recorded before rollups can get them from an explicit "Build overview" maintenance pass.
- **Semantics under aggregation.**
  - min and max come only from plottable samples (the `plottable()` rules).
  - Any gap in a bucket (event, status, drained or non-plottable) sets `gaps`, and the line breaks there.
  - Enums and bools are drawn as steps, never with a min/max band. A bucket shows its last state, and `changes > 0`
    marks it as mixed (hatched), with the number of transitions in the tooltip.

### 3. Bounds
- **Points:** buckets equal the plot's device-pixel width, at most 1024. That gives at most 4 points per bucket
  (4096 per curve), and at most 16 curves gives at most 65,536 points (about 1-2 MB).
- **Rows per pan or zoom cycle:** at most 200k across all curves (raw probe plus rollup rows). The target is a
  first paint within 150 ms at 7 d × 16 curves; this is to be measured.
- **Cancellation.**
  - Keep one query in flight plus one pending intent, latest wins (HistoryView already coalesces), and debounce wheel
    zoom by about 80 ms. While new data loads, keep drawing the previous view scaled to the new range.
  - The atomic cancel flag is checked per row (RecordingHistory.cpp:456), but cannot interrupt a single long step.
    The 7-day measurement must therefore show that the paged
    `SELECT * FROM (… UNION ALL …) ORDER BY t,seq,ord LIMIT ?` streams from both indexes. A "USE TEMP B-TREE FOR
    ORDER BY" over the whole range would sort everything on every page.

### 4. Optional storage thinning (retention) and millisecond time
- **Display thinning** is the rule above. **Storage thinning** would keep raw rows for the last N days and only
  rollups (min, max, last, count) beyond that.
  - It saves most of the file. Since recording version 7 a sample costs about 36 B (measured; about 215 B before it),
    which is about 350 MB for 16 Fields at 1 Hz over 7 d.
  - It irreversibly loses exact values, the exact cursor, the transitions inside a bucket and per-item statuses.
- **Where it runs:** never on the writer thread during a recording. Millions of DELETEs would compete with commits and
  grow the WAL.
  - Run it as an explicit maintenance pass on a worker, over closed runs whose rollups are complete, in bounded
    batches of about 10k rows per transaction.
  - Keep `events` and the batches they reference.
  - The file shrinks only after a VACUUM, which needs exclusive access and free disk space equal to the file, so offer
    it as a separate "Compact" action.
- **Schema:** rollups plus a per-run `raw_from_ns` marker.
  - A thinned file **must** be refused by older Clients: bump the version when a file is first thinned.
  - Otherwise an older Client silently shows holes and a cursor that finds nothing.
- **Decision:** off by default. The owner (or the user, per project) chooses N, sees the space it would free, and
  confirms that it cannot be undone.
- **Millisecond time-of-day labels:** the data supports them.
  - `batches.end_ns` is the PC's steady clock when the reply completed, in ns, and the time of every sample in it.
  - `batches.start_ns` and `end_ns` bracket the request; `batches.utc` is wall-clock ms, one per batch.
  - Every value of one reply shares one stamp: all Fields of a ReadMany, and later all members of a struct. The
    ordinal orders them.
  - Accuracy against the moment the device sampled is the round trip (start..end). It is about 1 ms on a LAN and more
    under load or on a slow serial link, and there is no device time.
  - Derive time-of-day labels as `run.utc + (end_ns - run.origin_ns)`, not from per-batch `utc`. That follows NTP
    steps, which would make millisecond labels jitter or run backwards. Keep `utc` as the record.
  - Over days the steady clock and UTC drift apart; the size of that drift is not established.

### 5. Files and measurement before claiming "fast"
- **Files** (the paths as they were planned on 14 November 2026)**:** in telemetry-qt-client,
  - app/RecordingHistory.{hpp,cpp}: the persistent reader, multi-curve requests, keyset tail, raw probe, rollup reads.
  - app/HistoryView.{hpp,cpp}: presets, bucket ring, hysteresis, debounce.
  - app/RecordingStore.{hpp,cpp}: rollup tables and the per-commit UPSERT.
  - app/qml/HistoryPlot.qml and TrendContent.qml: presets, step and mixed buckets.
  - doc/RECORDING_STORAGE.md, tests/RecordingStoreCheck.cpp, and a new tests/HistoryScaleCheck.cpp.
- **Measure:** generate the 7-day synthetic recording through RecordingStore itself, at 30 Fields × 1 Hz and
  16 Fields × 10 Hz, with gaps, an enum and a bool. Report:
  - bytes per sample and the file size
  - writer commit time p50/p99, with and without rollups
  - Follow tick time for 1 h × 16 curves
  - first paint and full cycle for 24 h, 7 d and All
  - the time from a pan's cancel until the reader is idle
  - peak memory
  - EXPLAIN QUERY PLAN for every query (no full-range temp B-tree)
  - WAL size while Trend follows a live recording

## TR-2: the Trend drawn by TracePlot (built 15 November 2026)

The owner, 15 November 2026: "the Plot with the Trends finished and convenient for analysis", and "the texts take a
lot of space; the graph should take that space". The Trend is now the live Plot's `TracePlot` over a recorded run,
so everything the Plot has works on a recording: the cursor and reference with Δ, the end pin and Measure, box zoom
and Back, copy picture, copy values and CSV, lanes for bools and enums, the curve dialog (colour, k·x+b),
measurement points, the axis switch and find. HistoryView, HistoryPlot.qml (Qt Graphs), its curve dialog and the Qt
Graphs dependency are gone.

- **The adapter.** `RecordedTraces` (client) holds a `WatchTraces` and fills it from the persistent reader for the
  run and session chosen: each reading as `TraceReading{its batch's end_ns, value}`, NaN for a gap, a bool or an enum
  as a state with its names, and the run's anchor (`runs.utc` at `runs.origin_ns`), so "From run start" counts from
  the run's origin and every time of day is the run's UTC plus the steady clock since.
- **Reading.** A value is read whole first: one page of every reading when that holds it (4,096), else the first,
  lowest, highest and last reading of 2,048 buckets (two reads of the reader's 1,024), so All draws at once with no
  peak lost; a state as its changes (the reader's new `Detail::Changes`, never its range's last left out). A value of
  at most 16,384 readings is then read in full (`Detail::Every`). Zoomed in to a view whose readings fit 16,384,
  every reading of the view (with half a view either side) is read and merged in place of the buckets there, at most
  every 150 ms, a newer view's read taking an older one's place on the curve's lane. A run this program writes is
  followed: every 500 ms each value's readings after its newest are read and appended
  (`WatchTraces::appendRecorded`), without copying the rest.
- **The dock.** `HistoryContent` puts the run picker ("Today 22:26") and + Value at the head of the
  Plot's header row and the recording's tag at its end (`TracePlot.leading`, `trailing`). The run picker's list
  has a row for each run, whatever breaks it had and however often the Watchlist was changed, newest first (of up to 4,096 runs and
  sessions of the file): "Today 22:26 to now" and "Recording" while written, its breaks with their reasons, "Cut short" for a run whose
  writer did not stop cleanly, and the file's path with Copy path and Show in folder at its foot. `ProjectTraces` looks for the other recordings of the
  project when the list opens (forty at the most, the newest first, one after another, each read again only when its file is
  another one) and gives the newest run of each to the library (`setBeside`), which lists them under their devices' names. + Value filters the
  run's values and ticks the plotted ones, 16 at most. Follow appears only for a run being written; All is the
  default and the presets end at the run's end; the axis defaults to "From run start (s)". The empty states are the
  designer's. `TracePlot.recording` gives the Plot the Trend's words and rules (UX).
- **Saved.** `recordingView` in project.json is version 4: the file, the run and session, the values plotted and
  their looks, and the axis. Versions 1 to 3 (a series by run, session and Field id, with a colour, a visibility and
  k and b) are read: each visible series is plotted by its path, its colour (a palette colour kept as the
  palette's) and k and b kept.
- **Found on the way (UX).** A curve drawn per pixel was a stroked line through each column's first, lowest, highest
  and last; 16 curves of 6,000 readings took 2.2 s a paint, which held the GUI thread whole while All followed a run.
  It is now a filled bar per column, the same pixels, 5 ms. A level Ctrl-drag did nothing (`QRectF::intersected`
  made a box with no height empty); it zooms the time again.
- **From another run.** + Value ends with "From another run…": a list of the file's other runs that have readings
  (straight to the values when there is one), then that run's values, ticked as the run's own are. A tick plots the
  value beside the shown run's curves under the key "measure/Voltage · 18:02" - the run's start, with the second when
  another run starts in the same minute and " · session N" for a run of several sessions - which the chip shows as
  it shows any path; the colour is the next free one of the palette. `RecordedTraces::valuesOf(run)` lists the values
  with their keys, `addFromRun(run, path)` plots one, `remove(key)` takes it off. The read of the curve is the
  ordinary one on its own run's series; `WatchTraces::setRecordedAnchor` gives the curve its run's origin and start,
  and the traces hold its readings where the axis puts them (UX `MIGRATION.md`): from its own start on "From run
  start (s)", so the runs overlay for comparison, at its own clock time on "Time of day". The range reads convert the
  view back to the curve's own time (`shiftNs`). An overlaid value stays when another run is chosen, follows only
  when its run is the one being written, and is not saved with the project (`capture` leaves it out).
- **Not built.** Measure past 16,384 readings a curve in view measures the buckets; the audit's raw statistics in a
  worker ("Measuring…") are still to do. Pins are not saved with the run, nor overlaid values.
