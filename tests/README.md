# Checks

`python tests/run_all.py --build <build dir> --output-dir <dir>` runs every check
below against a build and prints one line per check. The build must include the
checks (`-DTELEMETRY_CLIENT_BUILD_CHECKS=ON` in a separate verification build).
The optional [CLI preset template](../cmake/README.md) also provides a `verify`
configuration for an already configured command-line toolchain.

- **Output:** goes to a fresh directory outside the enclosing source workspace
  (the parent of this repository), as required by the process runners. For
  example, use a new directory under the user's artifacts directory.
- **Devices:** each check starts its own disposable emulated device, and nothing
  contacts real hardware.
- **Display:** the full suite checks floating-window activation, focus and
  rendered Qt Graphs frames. Use the native Windows platform without forcing
  `QT_QPA_PLATFORM` or `QT_QUICK_BACKEND`. On headless Linux, use an Xvfb desktop
  with a working Qt Graphs renderer. The `offscreen` platform is suitable only
  for component checks that do not need those windowing or rendering features;
  it is not a replacement for the desktop in this full suite.

The README's table lists what each check covers. This page gives the detail of the
device's own checks.

`telemetry-recording-store-checks` uses Qt Core/Sql without a window or device.
It checks exact raw values, independent numeric statuses, transaction failures,
bounded backpressure and project-owned paths. See
[Recording storage](../doc/RECORDING_STORAGE.md) for the ownership contract.

## Projects

`telemetry-project-state-checks` uses Qt Core alone. It checks the `.tproj` in
its folder: create, open by the file or the folder, the lock and its two
sentences, two files in a folder, New's refusals in the designer's words, rename
in place, a save that finds the file gone, a file opened without its folder,
links refused at every boundary, and a project deeper than MAX_PATH whose lock
(past 260 characters too) is released on close, so the same process opens it
again while a second writer is still kept out.

`telemetry-project-migration-checks` converts projects from before the file
(`.telemetry/project.json`) in temporary folders: by the folder and by the
manifest, with and without a display name, twice, under an earlier version's
lock, after a write cut short and after a crash before the manifest went, and
refused when the manifest cannot be converted. Its last case records a real
SQLite history in a project whose lock also passes MAX_PATH, converts the
project in the same process and requires every recording file byte for byte,
then reads it again through `HistoryView`.

In the window, `--project-check` drives New project with typed keys (the
preview and every refusal), Project settings' rename, the hidden project file,
the conversion question (Cancel, then Convert and open, and the Log's line), a
file opened without its folder, Recent projects (a file gone and Project not
found, Remove, ×, a row that opens), Close project and its released lock, the
Start card's and Files' recent rows, Project file missing with Close without
saving, and the connection the project keeps (made to the emulated device,
selected again on open, never connected), and Save project as: its proposal and
preview, the copy opened, Cancel with nothing left, and from Project file
missing. The recent list is a temporary file.

`telemetry-project-copy-checks` copies a project with a real recording: every
file byte for byte, `*.lock`, `-shm` and import staging left out, the `.tproj`
holding the state; recordings left out with their `recordingView`; a folder that
exists refused; Cancel at once and in the middle of a 96 MiB file removing every
file and folder it made (folders above the new one included); a file another
program holds open stopping the copy in the designer's words with nothing left;
and a deep target whose recording and project lock pass MAX_PATH, opened again
through `HistoryView`. `--project-start-check` holds a project, starts
the program on it and requires no main window and the refusal in its own window.
These use temporary folders only; they never open a project of the user's.

## Recorded-history rendering

`telemetry-history-plot-checks <output-prefix>` and
`telemetry-history-content-checks <output-prefix>` load the client's actual
`HistoryPlot.qml`, `HistoryContent.qml` and style resources. They use native Qt
Graphs and public Qt Test pointer/key events with bounded offline fixture data.
The first checks zoom, pan, axis alignment after resize, gaps, exact cursor text,
stale replies and invalid display input. The second checks Follow/Refresh,
committed viewport publication, exact recording counters and the empty state.
Both save screenshots and JSON results beside the supplied output prefix and
reject Qt/QML diagnostics, including renderer teardown.

These fixtures validate the rendering contract. The separate history-reader,
HistoryView and recording-window checks cover SQLite and project integration;
rendering fixtures alone do not establish end-to-end database behaviour.

`telemetry-history-multi-checks <output-prefix>` instead uses a real project,
`RecordingStore`, SQLite and `HistoryView` with the production `HistoryContent`
and Qt Graphs renderer. It drives Add, visibility, focus, removal and zoom,
checks exact per-series cursor strings and gaps, and captures narrow layouts.
It also enters color and `k*x+b` settings through real input events, checks
Apply/Cancel and restored settings, and verifies that both curves remain drawn
after repeated visibility changes. These automated input checks are separate
from a manual Qt Creator launch.
The headless `telemetry-history-view-checks` also checks the 16-series bound,
run/session refusal, identity-based restore, common Follow tail, stale replies
and atomic publication when a later curve query fails. Both are offline checks;
neither sends device requests or establishes human usability.

## Window checks

`telemetry-qt-client-checks` drives the real program window (`App` and `Main.qml`)
with mouse and key events.
- It never touches the user's layout or settings: a temporary file stands in for
  each.
- It exits non-zero on any failed check or QML warning.
- Before the engine closes, the engine's own count of objects still being
  created must stay at zero for five 16 ms turns, within 2 s. That count is the
  one Qt's "items in the process of being created at engine destruction" warning
  reports; `incubatingObjectCount()` misses a delegate dropped half made. It
  needs Qt's private QML header, for the checks only.
- The Python drivers `check_watchlist.py`, `check_watchlist_batch.py`,
  `check_batch.py` and `check_process_lifecycle.py` start the windowless device,
  then this executable against it.
- `measure_watchlist.py` (WL-6) measures the Watchlist at 32, 256 and 1024
  values, scalars or mixed, at 1 s, 250 ms and continuously, through
  `--watch-measure` against the device's `--watch-load` profile, and writes
  `results.json` and a Markdown table; it is not in `run_all.py`, since it takes
  minutes. `--rows 1024` limits it to one size; `--scroll` also moves the list
  through all its rows and back, 40 px every 16 ms, while it measures. The
  numbers and what they mean are in [WATCHLIST_SCALE.md](../doc/WATCHLIST_SCALE.md).
- `telemetry-history-measure <output dir> [--curves 16] [--rate 100]
  [--backlog 600] [--seconds 20] [--headless] [--digest]` (LP-1) measures
  Trend's Follow: a recording of N curves at a rate, its backlog written first,
  a live tail written while the production HistoryView and window follow it,
  and each refresh's wall time, GUI-thread time and processor time printed as
  a JSON line. `--digest` hashes 76 reader results over a fixed recording, to
  show two builds read the same. Not in `run_all.py`: a measurement. The
  numbers are in [RECORDING_STORAGE.md](../doc/RECORDING_STORAGE.md#reading-cost).
- `check_watchlist_batch.py` (WL-6) starts the device with its `--watch-load`
  profile, once with Batch and once with `--read-many-only`, and runs
  `--watch-batch-test`: the Watchlist watches two scalars, five struct and array
  Fields and two values of a 6 KiB array, reads them once and checks every value
  against its path. From the device's own trace of its replies it then requires
  one ReadMany, one Batch of the five Fields' FieldReads in row order and one
  FieldRead of the large array, which no Batch reply can carry; without Batch,
  six FieldReads instead.
- The native endpoint-selection input checks use the public Qt Test module.
  It is a test-only dependency; configuring with
  `TELEMETRY_CLIENT_BUILD_CHECKS=OFF` does not require it.
- `--bottom-panel-check` drives the actual Problems and Log panels: current
  problem counts, navigation from the status bar, filtered export captured before
  later log updates, one report of a dropped connection and the selected log row
  retained when a new event arrives. It uses isolated settings and localhost.
- `--workspace-check` exercises the shared Actions through real menu and key
  events, checks that disabled polling sends no requests, and opens each named
  dock through the same registry used by View. Checkmarks must follow Reset.
- `--command-palette-check` opens the host palette with actual Ctrl+Shift+P
  presses and drives its query, arrows, Enter, Escape and result clicks. It
  checks disabled commands, changing action state, single execution, focus
  restoration and opening from a floating dock. Filtering and selection must
  not send requests or execute mutations. An optional `--screenshot` also
  captures the compact palette and its empty search result.
- `--endpoint-selection-check` exercises two endpoint coordinators through one
  real TCP session: draft preservation, explicit discard, busy refusal and stale
  target invalidation, without mutations.
- `--endpoint-selection-ui-check` drives the actual tree menu and confirmation,
  including Return/Escape cancellation, focus from floating panels, independent
  Compare input and suppression of background shortcuts. `--screenshot` captures
  the real discard dialog.
- `--files-only-check` starts disposable Resource peers with missing or malformed
  descriptors. Each stays connected for List and Read, sends no Encoded request,
  and closes through Disconnect. The same native window must emit no QML warning.
- `--file-lifecycle-check` starts without a project or a connection, makes a
  project and connects the emulated device in its own process. It checks that
  the Files explorer's header buttons are shown with the pointer away, and that
  each disabled one says why - in brackets in its tooltip on hover, and as its
  accessible description - as the project and the connection come. It then
  opens the device's descriptor, changes a byte of the copy on disk and reads
  it again: the viewer must say why in words (its fingerprint no longer
  matches), and values.bin beside it must still be read with the connected
  device's descriptor. The protocol files must be read-only with their
  reasons - the toolbar's Edit and the Edit menu off, editing refused - and
  the broken descriptor mended through its Restore link and Save; a data file
  stays editable. Last, settings.csv saved with a changed byte must make Open
  ask before replacing it: Cancel keeps it, Open the device's version reads
  beside it, Replace reads over it, and a copy the same as the device's, or
  one whose device's bytes are not known, behaves as the design says. With
  `--screenshot` it saves the header before and after, the changed
  descriptor before and after it is read-only, and the question.
- `check_perspectives.py` drives the native perspective checks, then starts a
  separate process with the same isolated settings and layout files to verify
  restoration. The views keep the same session, providers, pending requests,
  unsaved file and Field draft. Failure controls exercise save refusal and
  corrupt layouts; checkmarks must still match the view that remains selected.

These are programmatic window and process checks. They complement interactive
inspection; they do not establish human usability, multi-monitor/DPI behaviour,
screen-reader behaviour or physical transport timing.

## The device's TCP boundaries: `check_tcp.py`

Tests the device's actual Qt socket server with Python's standard library alone:
no packages, generator or SDK imports.

```powershell
python -B tests/check_tcp.py --emulator <build>/telemetry-demo-device.exe --output-dir C:/test-results/tcp-01
python -B tests/check_tcp.py --emulator <build>/telemetry-demo-device.exe --output-dir C:/test-results/tcp-02 --profile legacy
```

**Running it:**
- The output directory must be new and outside the enclosing source workspace. An existing path is
  refused before the device starts.
- The runner starts its own device offscreen on a free localhost port.
- Socket calls have two-second timeouts, readiness eight seconds, and the device
  exits after 30 seconds.
- Cleanup closes only the runner's own socket and process.

**Reconnects:** a fixed delay is never assumed to process the old socket's FIN. The
read-only Config request retries only empty or reset refusals, for at most eight
seconds, until the old owner retires. Partial or invalid responses and timeouts fail
at once. No Write is retried, and the final counter check permits no extra
successful request.

**Profiles:**
- `--profile default` runs the ReadMany/Batch profile, where each new connection
  first selects its session with one Resource WRITE.
- `--profile legacy` runs `--legacy-profile`, which binds the session on the first
  request.

The same scenarios run on both, 213 checks on the default profile and 209 on the
legacy one:

- A partial Resource LIST followed by a real Descriptor STAT/READ.
- Every split point inside the 32-byte FieldRead header.
- Six FieldWrite header and body split points, with exact success replies.
- Concatenated requests, and unconsumed input retained while the socket transmits.
- A disconnect one byte before a complete Write: no setter is invoked.
- An oversized advertised body: the connection closes before any native mutation.
- A fresh connection after each refusal reads the prior configuration.
- Final native counters: exactly six writes, zero Commands and Services, 44
  requests.

**Results:** `summary.json` records the outcomes, the executable and runner SHA-256,
and the scope. The device's stdout and stderr are kept beside it.

**Scope:** these checks complement the SDK's portable `tests/tcp_stream` framing
tests and the program's window checks. They establish no hardware timing, network
throughput or keyboard coverage.

## Saving the configuration: `check_persistence.py`

```powershell
python tests/check_persistence.py --emulator <build>/telemetry-demo-device.exe --output-dir <new external directory>
```

Runs real localhost TCP requests against several device processes. 159 checks,
which establish that:

- uncommitted changes do not survive a restart, and an explicit commit does;
- a failed save reports *Failed* without replacing the previous file;
- an invalid document is refused without being overwritten;
- Reset returns to the stored configuration, so Reset followed by Commit keeps it;
- a store whose directory does not exist is refused at start, without creating it.

Mutation counters show that the restarts executed no extra mutation.

**Options and scenarios:**
- `--baseline <older telemetry-demo-device>` also compares the exact default and
  legacy Descriptor bytes with a previous build.
- One scenario sends a Commit without reading its reply, then checks the next
  process's state and counters.

**Scope:** this is a host-file example, not a power-loss or hardware test.
