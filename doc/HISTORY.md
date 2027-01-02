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

Each explicit start creates a new run. Stop, Disconnect, another project and
closing the window end it; opening a project or looking at history never starts
one. A connection that breaks off by itself is another matter, and is
[below](#when-the-connection-breaks-off).
The PC stores completion UTC and monotonic time; these are not timestamps from
the device or a guarantee that Fields were measured simultaneously.

The normal path is `devices/source_<token>/recordings/history.sqlite` inside
the project. A reported device identity can reuse that source database; without
one, a connection-local identity prevents unrelated connections being treated
as the same device. A schema fingerprint alone is never a device identity.
A device says its identity a moment after it connects: a start within that
moment waits for it, so the recording is filed under the device.
The recording folder and downloaded-device-file folder serve different purposes.
SQLite may keep WAL/SHM sidecars beside the database; keep them together and
back up the closed project rather than copying an active database file alone.

## When the connection breaks off

Polling that is recorded goes on in the same run when the device is back, and the
program looks for it by itself: "Looking for Pump 3 on COM6…" stands in the header
and at the foot of the window. It asks where the device was, after a pause of 1, 2,
5 and 10 seconds and of 10 from then on, for as long as the recording waits; where
nobody answers a try takes some seconds itself. A device
that comes and goes does not begin that anew; a connection that held for ten
seconds does. **Stop looking**, in both places, ends it: the recording still waits
then, and goes on once you connect, at the same place or at another port or
address. While it is looked for you can do that at any time, too.

Only what is needed to connect is sent for this. No write, no Command and no
Service is ever sent again by itself.

The time between is a break of the run: nothing is drawn or written over it, the
Trend and its list say from when to when and why, and the file has the reason
(the new session's event says `connection`). The Log has a line for it; breaks that
follow each other within ten minutes are one line, which counts them.

Three things are kept apart, and none stands for another: the description's
fingerprint says whether data and firmware fit, the device's ID says which
device it is, and the port or address says where it is connected.

| What is connected then | What happens |
|---|---|
| The device with the same ID and the same description | Its recording goes on, and polling with it. The Log says so, with the time nothing was recorded |
| A device with another ID | It stays connected, and nothing goes on or is looked for any more. One line in the Log says which device this is and which one was recorded |
| The same ID with another description, as after a change of its firmware | Nothing goes on, and one line says so: its values are other ones |
| A device that says no ID, or one that says an ID where the recorded one said none | It may be the same one and may not. The line at the foot of the window asks, with the name that is known, and nothing is polled or recorded before the answer. **Read once** reads the values, so that you can see whose they are: that is not recorded, and the question stays. After a *Yes* the ID belongs to the run: when the device that says it is there again, nothing is asked |

Beside **Stop looking** the foot of the window has **Don't go on**. The wait ends with that, with Stop, with Start (which
begins a run of its own; the Log says that the other one does not go on), with
another project, though the first one is opened again, with Clear recordings and
with the program. A recording that was stopped, or whose connection was closed
by hand, does not wait, and nothing is looked for; neither does a single read.

**When the disk stops it.** The disk is full, may not be written or does not keep
up, or another program, a backup say, holds the recording's file for longer than the
half minute it is waited for. Then too the night is not over: the foot of the window
says "Not recording since 22:14:03: the disk is full. Tried again every 10 s.",
Problems says the same and what to do, and once the file can be written the same run
goes on, with the reason of the hole in the file and in the list of runs. What was
read meanwhile is lost, and Problems says which responses had been taken already.
Polling waits with it. **Don't go on**, Start and the others above end this as well.
A recording that could not begin at all is said at once and not tried again.

And give each of your devices an ID of its own: with one ID in every board each of
them is the device that was recorded.

## Inspect a run

Open **Trend**. It draws a recorded run with the live Plot's component
(TR-2), so everything the Plot has works on a recording too: the cursor and a
pinned reference with each value's difference, the end pin and **Measure**,
a box drawn with Ctrl and a drag and **Back**, **Copy picture** and **Copy
values**, lanes for bools and enums, the curve
dialog (colour and a display-only `y = k x reading + b`), measurement points,
the axis switch and **Next change** / **Previous change**. It is the library's
`TelemetryHistoryPanel`, with the client's own words and its tag.

- **The run.** The run picker at the head of the header row names the run
  shown ("Today 22:26"). Its list holds every run of the recording, newest
  first, one row for each: its span ("Today 22:26 to 22:41, 15 min"), that this
  program or another one is recording it, that it goes on when the device is
  back, the breaks it had with their reasons, and "Cut short" for one whose
  writer did not stop cleanly. A Watchlist changed while it records is no
  break: the run goes on with the other values, and **+ Value** has all that it
  ever recorded. Each device has a recording of its own: once the project has those
  of more than one, the runs stand under their devices' names, the newest run of each
  other recording is a row there, which opens it, and the button says whose the run is
  ("Today 14:20 · Pump 3"). Those of boards that said no ID stand under "Without an ID". The
  others are looked for when the list is opened, not before, forty at the most, and the list
  says so where there are more. Its foot has the
  file's path, how large it is and what a day of recording adds, **Copy path**
  and **Show in folder**. An existing recording can
  also be opened from **Files > Project**. A run that begins is shown when the
  newest one of the same file was, also in a project opened again; an earlier
  run chosen, or every run on one axis, stays, and the new one is in the list.
- **Values.** **+ Value** lists the values recorded in the run, with a filter;
  a tick plots one, up to 16. A chip's x takes it off the Trend; the recording
  is unchanged. A run opened with nothing chosen shows the values the live
  Plot shows, when the run recorded them.
- **Every reading as CSV.** The picture of a disk at the end of the header row,
  and the graph's menu, save what is in view (or from the reference to the
  end), the whole run as it is drawn, or the run with all its values: the list
  says from when to when and how many rows it will be. Every reading is in the
  table, however far one is zoomed out. It is written in the background, with
  how far it is and **Cancel**, and is there whole or not at all.
- **Reading.** Each value is read whole first: every reading when there are at
  most 4,096, else the first, lowest, highest and last reading of each of
  2,048 buckets over the run, so **All** draws at once with no peak lost; a
  bool or an enum is read as its changes. A value of at most 16,384 readings
  is then read in full. Zoomed in to where the readings fit those 16,384,
  every reading of the view is read and put in place of the buckets there:
  the lines, the cursor, **Measure** and the copied values come from the
  readings as recorded. Measured over a longer view, the statistics are those
  of the buckets.
- **Every digit.** A recording keeps a number whole, and not how many digits after the point its device wants
  shown. So the list of values, the cursor, **Measure**, copied values and the CSV have every digit, also where the live
  Plot shows 230.1.
- **Time.** The axis counts from the run's start by default; its switch at the
  bottom right gives the time of day. Times of day come from the run's start
  on this PC's clock and the steady clock since, never from per-reading UTC.
- **Follow.** While this program writes the run shown, **Follow** is offered
  and the newest readings are read twice a second. A finished run has no
  Follow; the presets end at its end, and **All** is the default.
- **Gaps.** A break of the run is a band that says why, from the last answer
  to the next one, and not from a request that came back without one; where only the
  Watchlist was changed there is none, unless nothing was read for longer than
  about two readings, and a quarter of a second. Where the connection stood and
  nothing came for longer than five seconds and than three readings are apart, it
  is a break too, *nothing came*: the computer slept, or this program stood still.
  Only what is known makes one. How long the device takes for an answer is its own
  pace, and is a straight line; of values that the device sends only when they
  change nobody knows when the next one is due; and while the Watchlist is empty
  nothing is asked for. The file has the reason (the new session's event says
  `silence`); in the CSV the two rows lie that far apart, as at any break. A failed, unavailable or drained reading breaks the line. A U64 or
  S64 outside the plotting range of +-(2^53 - 1), a NaN, an infinity or an
  invalid bool is not drawn as a number.

The project keeps the Trend: the file, the run, the values plotted
and their looks, and the axis. A project saved by an earlier version (a series
by run, session and Field id, with a colour, a visibility and k and b) still
opens: each visible series is plotted by its path with its colour and k and b.
Reopening a project reads the recording again; it sends no device request.

## Storage trouble

Saved and accepted are different counters. Stop waits for accepted results to
be saved or explicitly reported failed. If storage cannot keep up, recording
stops visibly rather than overwriting old values, and is
[tried again](#when-the-connection-breaks-off) by itself.

A recording that ended by itself never reads as *History saved*. Problems, the
tag in Trend's header and the recorder's status say **Recording stopped**, why,
and up to when the values are saved: *Recording stopped: The connection to the
device was lost. Saved up to 24 Dec 15:22:51. It goes on when the device is back.*
That is the day and time of the last read which is in the file, not of the last one taken, so it is said only
once the queue is written out; until then the status says that the reads already
taken are being saved. With nothing in the file it says *No values were saved.* Such ends are a
lost or changed connection, polling that
ended or never began, and a watched value a recording cannot hold. SQLite's own words
stand in the list that the row of Problems opens. Stop,
Disconnect, another project and closing the window are asked for and stay a
good end, unless a read was lost.

An answer that the disk did not take is kept with its own words: of when it is, with how many
readings, in which recording it is missing and why, and when that went on without it. *Start* and
closing the window show them in "Readings that are not in the recording", with **Copy** and
**Discard**; a new recording has to wait for that. Several are kept beside each other, 32 at the
most, and of more it says how many there were. They can be put away while the recording goes on,
only not in the moment in which it ends, and a kept answer does not end the run at the next break.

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
