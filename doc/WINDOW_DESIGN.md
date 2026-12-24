# Telemetry Client: window design for the first release

Design spec of 11 November 2026, from the UX design review, which compared the
window organisation of FreeMASTER, Vector CANape, ETAS INCA, SEGGER J-Scope,
MCUViewer, PlotJuggler, Foxglove, UaExpert, Qt Creator, Serial Studio and
STM32CubeMonitor. Statements about other tools come from their documentation; the
choices for this program are the designer's judgement, to be confirmed with
users.

The program is the third part of Telemetry: `telemetry-sdk` (protocol, model,
clients; no GUI) and `telemetry-ux` (the GUI library) stay libraries, and this
program uses them. Qt Quick + C++, KDDockWidgets docking, an emulated device
built in for trying the program without hardware.

## What confuses an engineer today

Seen on the program connected to the emulator with 65 watched Fields:

- Connect and Disconnect are drawn as plain text; the one action that matters on
  first launch has no emphasis.
- Disconnected, eight buttons look active (Add selected Field, Read once, Start
  polling, Edit, Refresh, Clear ×2) and none can do anything.
- The Watchlist's fold box "Watchlist 65" reads like "select all".
- Watch rows show the value above the name, "Ok" at the far edge, a Remove button
  on every row and are about 48 px tall: 5 of 65 fit on screen.
- Protocol words in the operator's view: "ReadMany (unavailable)", "Nominal
  interval. Fields are read sequentially.", "1,000" with a comma.
- The editor is titled "Selected endpoint" twice, and says "signals.Signal61"
  above "Select a Field, then press Refresh".
- Trend asks for a Field twice and forgets it after a reconnect.
- Nothing said that the emulator had to be started separately. (Since then the
  emulated device is built in: one entry in the device list, §4.)

## Which pattern we take

| Part | What the tools do | Our choice and why |
| --- | --- | --- |
| Connection | A dialog first (J-Scope, CANape) or an always-visible selector (Serial Studio, Qt Creator's kit selector) | An always-visible address field with a recent list and one Connect button: a reconnect is one click, a dialog costs two steps every time |
| Signal browser | A docked list (UaExpert, CANape, PlotJuggler, Foxglove) or a modal import from an ELF (J-Scope, MCUViewer) | A docked tree with a filter: the device describes itself, there is nothing to import, and the list stays open while adding |
| Adding to the watch | Drag from the list (UaExpert, CANape, PlotJuggler, MCUViewer, Foxglove) | Ticking a signal in the tree **is** "watched" (untick removes); drag and a context menu as extras. Adding sends nothing to the device, so no confirmation |
| Watch | J-Scope's table with colour, name, value, min, max; UaExpert's status and time; FreeMASTER edits in the grid; our web Watchlist is a Field / Value / Status table | A J-Scope-style table whose colour column links each row to its plot line, with UaExpert's status and age; a writable value is changed in its own row (§3) |
| Plot | J-Scope: one graph, all symbols, cursor, pause; Foxglove: series list, secondary axis, synced zoom; PlotJuggler: split plots | J-Scope's model first: one plot, several series, colours shared with the table; Foxglove's extras later |
| Changing a parameter | FreeMASTER edits in the grid; CANape puts parameters beside the graphic; INCA has working and reference pages; our web panel applies, reads back and words a refusal | CANape's arrangement with our web panel's meaning: the editor beside the live values, so the effect of Apply is seen at once |
| Status | J-Scope's status bar; a web panel's footer | A status bar |
| Views | Qt Creator's full-screen modes; CANape keeps both kinds of window in one display; CubeMonitor separates editor and dashboard | One layout now (below) |
| First run | J-Scope's welcome dialog; Qt Creator's Welcome mode; Serial Studio reaches data in 5 actions | A start card inside the Watch area, not a modal dialog |

## 1. The main window

**Header, left to right:** an editable `host:port` field with a recent-connections
dropdown; **Connect**, one framed button in the accent colour that becomes
**Disconnect**; a state chip — grey "Not connected", "Connecting… [Cancel]", green
"Connected · <device>", red "Connection lost 12:04 [Reconnect]"; a polling chip
"Polling 12 · 500 ms [Stop]" shown only while polling, so it stays visible when the
Watch is hidden; a gap; the change lock "Read-only 🔒", turning into amber
"Changes allowed [Lock]"; "Find signal (Ctrl+K)". "Telemetry Client" moves to the
window title.

**Menus:** File (Connect, Recent, Disconnect, Exit); View, which
replaces "Panels" (checkmarks for Device tree, Watch, Trend, Details; an
**Advanced** submenu with Batch and Log, all closed by
default; Reset layout); Device (Read all now F5, Start/Stop polling Ctrl+F5, Allow
changes); Help (Keyboard shortcuts, About).

**Default docks at 1360×860:**

```
+---------------------------------------------------------------------------------+
| File View Device Help                                                           |
| [Emulated device v] [Disconnect] (o Connected)    Polling 12-500ms [Stop]     |
|                                          Read-only [lock]   [Find signal Ctrl+K]|
+-------------+-------------------------------------+-----------------------------+
| Device tree | Watch              [> Start] [Read] | Trend   [Pause] [1m v] [Fit]|
| [filter   ] | interval [500 ms v]          12 sig | # Voltage 230.1 V           |
| v measure   | #  Name     Value  Unit  Age Status | # Current   2.01 A          |
|  [x]Voltage | #  Voltage  230.12  V   0.3s  .     |  ~~~~~~~~~~~~~~~~~~~~~~     |
|  [x]Current | #  Current    2.01  A   0.3s  .     |  12:04:10      12:04:40     |
|  [ ]Power   |    Power     460.0  W   0.3s  .     +-----------------------------+
| > device    |    Counter     130  -   3.1s stale  | Details                     |
| > signals   |                                     | measure.Voltage  F64 RO     |
|  260 px     |  fills (~560 px)                    | 230.12 V  [Read] [Edit...]  |
|             |                                     |  ~520 px; Trend 60 %        |
+-------------+-------------------------------------+-----------------------------+
| 127.0.0.1:5577 TCP - schema 3f2a - 112 signals | read 12/12 ok in 38 ms 12:04:41|
|                                     | trend 312/512 | errors 0 (opens Log)       |
+---------------------------------------------------------------------------------+
```

The Watch gets the full height (about 22 rows of 28 px instead of 5); Trend gets
the width a time axis needs; Details is the property pane for whatever is
selected in the tree or the Watch; Batch is a developer tool under
View > Advanced. (A Compare dock, a second editor on the same connection, was
here until CD-1 removed it on 8 December 2026, and an empty "Your own panel"
until 1.2.0: the client is a tool for checking an instrument, and a program for
a device is a Qt project of its own.)

**Empty states.** Disconnected, the only active control is Connect, and every
other button looks disabled. Watch shows the start card (§4); the tree "Connect to
see the device's signals."; Trend "Plots appear here for ticked signals."; Details
"Select a signal."

**Right after connecting** the tree fills with its first group expanded; the Watch
card offers **[Watch the 4 signals in measure]**, one explicit click; polling
starts only from Start or the polling chip. On a device seen before, the last
watched set comes back with "Start polling?" — never by itself.

**Status bar:** address, transport and schema; number of signals; the last read
(ok/total, how long, when); trend buffer use; an error count that opens the Log.

## 2. Measure / Configure / Developer: later, as presets

Not in the first release. Ship one measurement-first layout with the advanced
panels under View > Advanced. When the Configure table exists (Device / New /
State columns, Apply with readback, Commit), add **named layout presets over the
one docking area** — View > Measure / Configure, Ctrl+1/2, saved with the layout
saver, each keeping the user's changes — and keep Watch and Trend in both.
Developer stays a View menu entry, not a preset.

Why: at the bench configuring and measuring alternate (change Gain, watch the
effect); a full-screen mode would hide the effect of a change, which is why CANape
keeps both in one display. Today a Configure view would hold only the endpoint
editor.

## 3. Watch table and Trend v2

### Watch

**The model: Eclipse / STM32CubeIDE Live Expressions, plus writing** (the
owner's direction, 2026-11-11). Values update live while polling; a writable
Field is changed in its own row (double-click the value or ✎, Enter writes, Esc
cancels, the same validation as Details, only with *Changes allowed*). Per-row
number format (dec / hex / bin) and typing a Field's name to add it, as Live
Expressions does; struct and array members expand as a tree (S3-A). **Only
Fields** ever enter the Watchlist — never Commands or Services — in every path
in: Watch, Watch this group, Watch all Fields, ticking, find.

Writes interleave with polling instead of waiting for it to stop: the
Watchlist keeps at most one portion (≤ 32 Fields) in the session's ordered
FIFO, so a write waits behind one exchange at most; while it is in flight the
Watchlist sends nothing; afterwards the written Field is read again at once if
this cycle had already read it, and after a Command, Service or Batch the next
cycle follows immediately rather than on the timer.

| Column | Content | Alignment | Value unknown |
| --- | --- | --- | --- |
| ● | colour swatch; also the "plotted" toggle | — | — |
| Name | presentation label, else the last path part; parent muted when names collide; full path in the tooltip | left | — |
| Value | tabular digits; precision from presentation metadata, else exact | right | "—" if never read |
| Unit | from metadata | left | empty, not "?" |
| Age | time since the value arrived, e.g. "0.3 s" | right | "—" if never read |
| Status | a dot for OK; words only for a problem: stale, error text, not read, refused, disconnected | left | — |

Hidden columns from the header's menu: Path, Type, Min, Max, Received at. Stale
means older than three intervals: greyed, its age still counting.

**Row actions:** no Remove button per row. Delete removes the selection; the
context menu offers Read now, Plot / Unplot, Show details, Copy value, Copy path,
Remove; double-click opens Details. **Keyboard:** click, Shift and Ctrl select;
Ctrl+A; Ctrl+C copies Name, Value and Unit tab-separated; arrows; Enter opens
Details; Space toggles Plot; F5 reads once; Ctrl+F5 starts or stops polling.
**Toolbar:** Start/Stop, Read once, interval presets 100 / 200 / 500 / 1000 /
2000 ms and a custom value, the signal count. The ReadMany/Individual choice
(automatic), the fold box and "Add selected Field" move to Advanced; "Clear"
becomes "Remove all" in the ⋯ menu. **Rows survive a lost connection**, marked
"disconnected", their age counting.

### Trend v2

Up to 8 series, each bound to a watched Field by id or path, not by row; colour
shared with the Watch swatch; a legend with swatch, name, latest value and unit,
where a click hides or shows the series; one Y axis with autoscale, **Fit** and a
manual min/max lock; the X axis in clock time labelled "time received", with
windows of 30 s, 1, 5 and 15 min; **Pause view / Live**, which freezes only the
display (Trend never starts or stops polling); a hover cursor listing every
visible series at that time; the line breaks across a lost connection, a stale
period or an error; the buffer limit stated ("last 4 min kept").

Later: a second Trend dock, per-unit axes, XY plots, CSV export, math channels,
triggers, device timestamps.

## 4. First run

1. The emulated device is built into the program (an option, ON by default) and
   is the first entry of the device list. The user never manages it: Connect
   starts it inside the program and connects; Disconnect closes it. While
   connected to it, *Device > Emulated device settings…* changes its inputs
   (Voltage, Current) so the watched values move.
2. The Watch start card while disconnected: the device list (the emulated device,
   then recent addresses); a click connects.
3. No network scan: it would be a hidden request.
4. Errors say what to do next, worded by kind rather than by the library's text;
   a foreign server gets "This is not a Telemetry device".
5. A lost connection shows a red chip with [Retry], one click; watched rows and
   plotted series are kept.

Result: Run → [Connect] on *Emulated device* → Watch from the tree → [Start]:
live values and a plot without hardware.

## 5. Implementation steps, one pull request each

| # | Where | Step | Size |
| --- | --- | --- | --- |
| 1 | program | Header and menus: address field with recent list, framed primary Connect/Disconnect, state and polling chips, change lock; View menu with checkmarks and Advanced; the default docks above; fix the frameless header buttons in `TelemetryDark` | S |
| 2 | UX | Watch table v1: `WatchlistPanel` as a `TableView` with a header, 28 px rows, the columns and keys above; roles for unit and time received on top of the typed sample roles; empty states that follow the connection | M |
| 3 | UX | Keep work across a lost connection: rows, Trend series and selection matched again by path after a reconnect, values stale meanwhile | M |
| 4 | UX | Tree: ticking means watched; Enter in the search adds the result; context menu (Watch, Plot, Details, Copy path, Watch this group); drag onto Watch and Trend; a find API for Ctrl+K | M |
| 5 | program | First run: the emulated device built in as the first entry of the device list, closed on Disconnect, with its settings window; the start card; error texts that say what to do next | M |
| 6 | UX | Trend v2 as above | L |
| 7 | program | Status bar and a Log dock of connection events and refusals with their times | S |
| 8 | program | Memory per device: the watched set and plotted series per recent connection; "Watch measure" offered on first connection; the first step towards workspace files | M |

Steps 1 and 2 can go in parallel; 6 needs 2 and 3; 8 needs 3.
