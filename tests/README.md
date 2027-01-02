# Checks

`python tests/run_all.py --build <build dir> --output-dir <dir>` runs every check
below against a build and prints one line per check. The build must include the
checks (`-DTELEMETRY_CLIENT_BUILD_CHECKS=ON` in a separate verification build).
The optional [CLI preset template](../cmake/README.md) also provides a `verify`
configuration for an already configured command-line toolchain.

The Python checks, `checks.cpp` and the headers that several checks share lie in
this directory. The other C++ checks and the QML fixtures lie in subdirectories
by the topics of `app/`: `connection/`, `device/`, `files/`, `program/`, `project/`,
`recording/`, `serial/`, `watch/` and `workspace/`.

- **Output:** goes to a fresh directory outside the enclosing source workspace
  (the parent of this repository), as required by the process runners. For
  example, use a new directory under the user's artifacts directory.
- **Devices:** each check starts its own disposable emulated device, and nothing
  contacts real hardware. The checks count the Basic model's tree, so each
  chooses it: `--profile basic` for the windowless device, and
  `demo::setDefaultProfile(emulator::Profile::Basic)` in the main of a check
  that makes one in its own process. The program itself serves Rich.
- **Display:** the full suite checks floating-window activation, focus and
  rendered frames. Use the native Windows platform without forcing
  `QT_QPA_PLATFORM` or `QT_QUICK_BACKEND`. On headless Linux, use an Xvfb
  desktop. The `offscreen` platform is no replacement for the desktop in this
  full suite: with it `--offscreen` runs what is true there, and says what it
  leaves out.
- **What each has said** is kept whole, a file for each, in `said/` of the output
  directory.

## On GitHub

Each pull request is built whole on a clean computer, on Windows with the kit that Qt's installer
gives (MinGW) and on Linux with GCC, and its checks run there without a desktop
([client.yml](../.github/workflows/client.yml)). The same by hand:

```powershell
python tests/run_all.py --offscreen --build <build dir> --output-dir <dir>
```

- **It does not take the place of the whole suite on a desktop,** which is run before each release. What only a desktop can judge stands in
  one list, `NEEDS_DESKTOP` in [run_all.py](run_all.py), with the reason, and the end of a run names each: the menus of rows, Problems and the
  Log, the project's window, and the tooltip of a button that is off. So does *Your own Qt program* from end to end, which needs the installed libraries.
  A check that fails offscreen for such a reason belongs into that list, and one that is only slow does not.
- **The parts:** `--part build` looks at the sources and the build tree, `--part 1/2` and `2/2` share the others. On GitHub the
  build is one job and each part another; the programs go from one to the other. A part that nears two thirds of its time limit is to be split
  again, not given more time.
- **Nothing runs twice:** a merge moves `main` to the commit that was checked, and
  [main.yml](../.github/workflows/main.yml) sees that it was. One that was not is checked then.
- **The kit** is in [setup-kit](../.github/actions/setup-kit/action.yml) and is kept between runs by its versions. The jobs use no secret, so a
  pull request from a fork is checked like any other.

The README's table lists what each check covers. This page gives the detail of the
device's own checks.

The recording store and its reader are telemetry-ux's since DQ-1e, and so are
their checks ([tests/recording](https://github.com/shpegun60/telemetry-ux/blob/main/tests/recording/README.md)).
Here is what knows projects: `telemetry-watch-recording-checks` and
`telemetry-recorded-traces-checks`. See
[Recording storage](../doc/RECORDING_STORAGE.md) for the ownership contract.
`telemetry-watch-recording-checks <new folder>` runs every case, and with names after
the folder only those: `pause-of-the-disk` (a second connection holds the file for 3 s
while 2,048 values are polled at full speed; the polling goes on and every request is in
the file afterwards), `full-watchlist` (8,192 values read and recorded, and sixty of them
taken out one by one under polling, which begins a few sessions and not sixty), `quick-edits` (the Watchlist changed eleven times between two reads, thirty rounds),
`quick-edits-with-plot` (changed while only a read of the Plot's own is under way, and again
while one of the list is), `plot-reads-alone` and `plot-reads-on` (the Watchlist does not start,
or ends, while the Plot reads on: the recording ends with the reason), `read-once-half` (a read
once that stops part way is not *History saved*),
`name-being-read` (*Start* while the device's name is still on its way, held back by `HeldLink`: the
recording waits for it and is the device's; stopped, or the device gone, before that, nothing is recorded),
the five called `goes-on…`, `read-while-asked`, `file-held-at-return` and `stopped-past-it` (a connection that breaks off while it is
recorded: the same device goes on in the same run, another one does not, one without an ID is asked about, and the values may be read before the
answer; the file held just then; polling stopped past the recorder),
`disk-stops` (a full disk, a file that may not be written and one held for good, each from a storage
driver of the check, `FailingDisk.hpp`: the run is asked for again every so often and goes on, with the
reason in the file), `nothing-came` (the program stands still and the computer sleeps while the connection stands, and a late answer is neither), `nothing-asked` (the Watchlist is emptied for a while), `breaks-without-a-value` (one hole where the device came back twice and no value did,
and never a time of year 1), `silent-line` (a request that runs out of its own time is no Stop),
`trend-follows` (which run the Trend shows when another begins: the new one after the newest of the
file, in a project opened again too, and never in place of an earlier one that was chosen),
`what-is-missing` (the sentence for each condition Start lacks), `none-on-this-device` (a list
of which the device has no value, at the start and after an edit), `more-than-it-takes`
(names too long, on a made-up list), `storage-behind` and `storage-held` (a disk that
really can't keep up, with a small queue and a short wait set by the check: the recording stops, says
so, and goes on in the same run).
`--close-while-saving-check wait`, `now` and `lost` close the real window while a second connection
holds the recording's file: the status line and the question say so and until when, Cancel keeps
the window, the project's refusal names it, and the window closes by itself with every read
saved once the file is free, or at once on *Close now*; when the file is not given back in time it
stays open and says which reads were lost. `kept` closes it over an answer that a full disk did not take (`FailingDisk`), while
the recording has gone on by itself: what it is, when and why stands there, and *Discard and close* does both.
`--look-again-check` has the whole of it in the real window, with a device that goes for three seconds, ten times one after the other, for good, and
comes back as another one or without an ID: which one is looked for and where stands in the header and at the foot, with pauses that grow, until it is
back or somebody stops it, between two tries and in the middle of one; what a person types into the panel meanwhile is his, a press on *Connect* goes
before a try, the Log has a line and not one for each time, and nothing is written or called. It takes five minutes, for the pauses are real. The
serial checks' `session` has the port that is not there, is taken by another program, and is there again under its name.

## Projects

`telemetry-project-state-checks` uses Qt Core alone. It checks the `.tproj` in
its folder: create, open by the file or the folder, the lock and its two
sentences, two files in a folder (either is opened by its file, the folder alone is refused
with the way on, one window at a time works in it), New's refusals in the designer's words, rename
in place, a save that finds the file gone, a file opened without its folder,
links refused at every boundary, and a project deeper than MAX_PATH whose lock
(past 260 characters too) is released on close, so the same process opens it
again while a second writer is still kept out. A project with a full Watchlist, past
1 MiB, is saved compact and opened, one with indents opens too, and one byte past 8 MiB is
refused in words.

`telemetry-project-migration-checks` converts projects from before the file
(`.telemetry/project.json`) in temporary folders: by the folder and by the
manifest, with and without a display name, twice, under an earlier version's
lock, after a write cut short and after a crash before the manifest went, and
refused when the manifest cannot be converted. Its last case records a real
SQLite history in a project whose lock also passes MAX_PATH, converts the
project in the same process and requires every recording file byte for byte,
then reads it again through `RecordedTraces`.

In the window, `--project-check` drives New project with typed keys (the
preview and every refusal, Enter with the last letter, a disk that is slow to answer),
Project settings' rename, the hidden project file,
the conversion question (Cancel, then Convert and open, and the Log's line), a
file opened without its folder, Recent projects (a file gone and Project not
found, Remove, × by a click and by Enter, a row that opens), Close project and its released lock, the
Start card's and Files' recent rows, Project file missing with Close without
saving, and the connection the project keeps (made to the emulated device,
selected again on open, never connected), and Save project as: its proposal and
preview, the copy opened, Cancel with nothing left, and from Project file
missing. The recent list is a temporary file.

`telemetry-project-plan-checks` holds what New project and Save project as ask the disk
(`ProjectPlan`), with a stand-in for a slow one: a name or a location no disk is needed for is
answered at once; twelve letters typed ask it once, when the typing rests, in another thread;
Create asks at once; an answer to words typed over is dropped; and while a location does not
answer, the next question waits for it or for a second.

`telemetry-recent-projects-checks` holds the list of recent projects. Two windows, the other
one this program started again: of projects opened in both none is lost, the newest use is
first, one removed or cleared in one is not brought back by the other, and a renamed one keeps
its place. While another program holds the file, for itself or only to read, nothing in it is lost,
the change is written with the next one or as the window closes, and what other windows did meanwhile
stands. A window that starts reads the list in its turn. A drive that does not answer is asked once however
often the lists are shown, never in the window's thread, and the program ends without its answer.

`telemetry-project-copy-checks` copies a project with a real recording: every
file byte for byte, `*.lock`, `-shm`, import staging and another project's `.tproj` in the
folder left out (also when the copy takes that one's name), the `.tproj`
holding the state; recordings left out with their `recordingView`; every file with the time it
was written, so the newest kept Modbus map is the same one; every file flushed once it is whole, a
large one in parts, before the `.tproj` is there, and a disk that refuses then stopping the
copy with nothing left (a stand-in for the flush); a folder that exists refused; Cancel at once and in the middle of a 96 MiB file removing every
file and folder it made (folders above the new one included); a file another
program holds open stopping the copy in the designer's words with nothing left;
and a deep target whose recording and project lock pass MAX_PATH, opened again
through `RecordedTraces`. `--project-start-check` holds a project, starts
the program on it and requires no main window and the refusal in its own window.
These use temporary folders only; they never open a project of the user's.

`--project-data-check` holds the data a project keeps: a project whose Watchlist
this program cannot read is opened, changed and saved, and its file's Watchlist,
open documents and Plot are still as written; Close project leaves no undo step;
a New project made without a device keeps its Watchlist at the first connection;
a row removed offline is removed from the saved project; opening a project offline
does not show the earlier project's rows; after Start asked for a project and none
was opened - missing, refused, broken, declined or cancelled - the next project
opens as it was saved and nothing polls; limits, formats, columns, sort, tree, folds,
interval and curves of a project go into no project made after it or from it, and
come back with it, the folds too, but for the branch of a value chosen just now; the arrangement
chosen in a project is the one it opens with from the menu, one kept as before Client 1.0 too;
each document comes back as Decoded, Table, Text or Hex, as it was saved; without a project the
question at closing names the window's layout; Save project as leaves the original's Trend view; a saved layout without a newer panel is kept and the panel stays
closed; in a copy the newest kept Modbus map is the same device's; a kept map another program
holds is not deleted, and one that can't be kept is said in the Log once for a connection; a file
opened for another program whose tab is closed while it is read is not handed over by a later Open
(the system's handler is a stand-in); device names Windows refuses are kept under a name it accepts; and a
project file that cannot be written asks "Close without saving" instead of only
refusing the close. `--close-during-write-check` starts a write to the device and
closes the window: it asks, its default is to wait, and the window closes only when
the file is written and read back the same. A write that stops part way, ends with a
question, was not checked or was cancelled before its turn leaves it open with that on
the screen. `--question-check` runs `actions/SetSpeed` and `actions/Reset` of the rich model in Details and in a
Batch: each time it is asked first, in the device's words, and sent at *Run* alone; and its meter's values are drawn with
as many digits as it says, whole in the tooltip and in the copied table. `--screenshot question.png` keeps four pictures.
A check answers a question of the library with `AnswerQuestion.hpp`, after the time of a double click and with the
mouse: the button's own signal would go past what guards it. `--close-during-call-check` closes the window while the rich model has not answered
a Service that takes 2.5 s, a Batch with it, or a Command: the window waits, asks when the answer takes longer
than a moment (`--screenshot` captures the question), stays open when it is lost, and closes by
itself without a question when a Command is answered at once. A value applied in Details, one written from the
Watchlist and a Batch of writes alone are waited for and asked about in the same way, and a question
answered with Cancel in its first moment does not come back.
`--close-together-check` closes it over several things at once, named after it and joined by `+`:
`file` (being written), `call` (a Service), `document` (not saved), `missing` (the project's file), `recording`,
`held` (its file, by a second connection). The link holds back the device's answers (`HeldLink`). *Cancel* at the
second question keeps the window and forgets the first answer; then *Close now* at each closes it, each asked
once. `write-wait` writes a value and waits: the window closes when it is answered. `--project-presentation-check` also holds the same contract
for `ProjectPresentation` alone (`unrestored`, also for a project opened again, offline adopt and offline
edits), that a branch folded in the saved tree is folded when its rows are put back, with a device and without,
that rows a busy device could not take are put on it when it is free and what is edited then is saved, and that a
view costs itself alone: 32,768 number formats are restored, one more or any invalid view
is left out and said in one line, with the rows and the documents restored.

`--recent-double-click-check` double clicks each of five recent projects on the start
card, at three heights of the window, until a device's row comes under the pointer when
the project opens: the project is open and nothing is connected. A click elsewhere on that
row works at once, one at the place itself half a second later, and what the window says
of a project that is gone or damaged stays on the screen.

`--write-questions-check` orders two writes to the emulated device at once, and the device has
another file than either copy was read from: one question at a time, before each write and after
it, each with its own file and words, and Write anyway writes that file. The questions are the
library's (telemetry-ux, `tests/qml_files` holds every order of ends); `files/AskedWrite.hpp` reads and
answers them as a person does. The connection ends with a question on the screen: it goes, and
Problems says what there is to know. Then Read-only at the moment a write waits, compares, is being
written, is asked about, is asked for by the window and past it: only the one that is being written
reaches the device, and the others say why. Nor is the device renamed. Then the emulated device has room for
16 KiB, and takes no file for five seconds (`Options::files`): each in its own words, with *Write again…*, and the same write is good
once it can be. At the end a write is cut
and another project is opened: the program says what the device has, and the copy stays in the project it is of.
Its links are pressed in Problems and in Transfers without a connection, on another device, Read-only and in that other
project: nothing goes, and why is read at the foot of the window and in the Log.

`--file-questions-check -platform offscreen` holds that no file of the device takes the place of one here unasked: Enter on
three files without a project opens all three once there is one; with two changed copies among them each is asked about in its
turn, the third opens, a double click answers one question and not the next, and a file that still waited when the connection
ended is named in the Log; *Read again from the device* over edits not saved is one question, from the Viewer's own button too.
A copy edited or saved in a floating Viewer while it is asked about, and another device connected under the question, are asked
about again. Then downloads, through Qt's own dialogs, which is why it is offscreen: the place offered, the folder of the
project's copies refused for one file and for three, a folder that has some of the files asked about once (*Cancel*, *Skip
those*, *Replace*), a second download that waits for the first one's question, a file that came to its place or was saved there after
the answer, asked about alone, and the tab of a file that was downloaded over: under another letter case, and with edits not
saved, kept, undone and done again, dropped, and undone or saved while it is asked. A folder in the place of a file is not
asked about as one.

`--viewer-tabs-check -platform offscreen` walks what a person does with files (doc/DEVICE_FILES.md, whose numbers its lines carry)
where no other check does: a file asked for without a project; the tabs with their names, by click, arrows, Ctrl+Tab and every way to
close, the keys in a file, in a tree, in a table, in *Files* and in a Viewer of its own window; the menu of a tab, item by item; edits
closed with *Save*, *Discard* and *Cancel*; a copy that another program changed; a file while it is written; *Write anyway* and
*Cancel all* in Transfers, the status bar, *Show downloaded files*; how *Files* shares its height; and `files/saved-by-1.6.0`, a
project as the released 1.6.0 wrote it. The desktop is asked through Qt's own handler, so nothing is opened.

`--file-menus-check -platform offscreen` opens the menu of a tab of the Viewer and the one of a file of the project, and takes
the tab, or the file, away while it is open: the window's shortcuts work, and every menu opens afterwards.

## A program of one's own, without its window: `telemetry-own-program-checks`

Runs `ProgramSource`, `ProgramNeeds`, `ProgramMaker` and `OwnPrograms` of `app/program/` over folders made for the check. It
looks for nothing on the real computer and keeps nothing in this person's settings. Its parts may be named; without a name all run:

| Part | |
| --- | --- |
| `source` | the device in the window's header: connected, a file with and without its `identity.bin`, five kinds of files that are no description |
| `needs` | Python, Qt and the libraries, each missing, too old, not whole and there; the folder a person names; *Look again*; the console window that sets up Python and Qt Creator, through stand-ins; a drive that does not answer |
| `maker` | over a stand-in for the script: what it is asked and when, the ticks, 65 values and 8,000, the problems and what mends them, a plan that is overtaken, the making, a script that is held up |
| `programs` | every state of a program in the list; *Update*, *Works with*, *Undo* and the file of this computer's folders each change one file and no other, by bytes and times; *Undo* after a restart, and refused once somebody else changed the file; two windows with one list; a computer in the network that does not answer |
| `follow` | the models on the client's connection to the emulated device: who it is, and with `--python` that the script knows every value the Watchlist can hold by the Watchlist's own name |
| `scripts` | `own-program` beside the program is whole, and the states of `create_project.py` are the ones the client knows. With `--python <python.exe>`, as `run_all.py` gives it, the real script plans and makes a program |

Nothing is built in it: a program that is built and connected is a check of the window's.

## A program of one's own, its window

More of them, all offscreen:

- **`telemetry-own-program-window-checks -platform offscreen`** has the window over stand-ins of its four models
  (`tests/program/WindowFixture.qml`). Every state that a model names has words in `app/program/Words.js`, and no words
  are there for a state that is none; each state is brought about and its words read off the window; each button is pressed
  and what it asks of the models is looked at. Then the list with every kind of change, the walk of Tab, Enter, Esc and
  the arrows, what a screen reader is told, and at 520, 880 and 1200 px with two sizes of letters that no word is cut and none stands
  outside. The page behind each link is there in this checkout's `telemetry-ux`. `--pictures <dir>` keeps a picture of each state:
  look at them after a change. `QT_SCALE_FACTOR=2` before it draws them twice as large.
- **`telemetry-qt-client-checks -platform offscreen --own-program-check`** is the client's own window with a computer and
  a script made for the check: the ways into it, that no disk and no script is asked before it was opened nor after it was closed, that it
  follows the Watchlist, the Plot and the connection, and that Qt Creator, a stand-in, is started with the right file after the question.
  From the device's own `descriptor.bin` in Files it shows the connected device, whatever file was opened before.
- **`telemetry-qt-client-checks -platform offscreen --own-program-close-check`** closes the client while the files of a program are being made:
  no window is left that would keep it running, and what was begun is whole.
- **`telemetry-qt-client-checks -platform offscreen --own-program-build-check <libraries> --python <python.exe>`** goes the whole way once, with
  the real script, compiler and training device of the installed libraries (`tools/install_packages.py` of telemetry-ux made that folder):
  a program for only firmware 1.0 is made, built, started and connected; the device gets firmware 2.0 and the program refuses it; *Update*
  changes one file; built again it names the line to look at and connects. Some minutes. `run_all.py` runs it with `--libraries`.

## The emulated device's Modbus map

`telemetry-demo-modbus-file-checks` starts the emulated device in each model and
lists its files through a real session: Basic lists `/telemetry/modbus.bin` with
its map, Rich and Large list no such file (a map a device does not declare has
no file; the client then says the device publishes no Modbus map).

`telemetry-demo-thread-checks` holds the emulated device to its own pace: its
pushes and its Counter go on through a 500 ms stall of the window's thread, a
rename still under way does not overwrite a newer one, and a sample period
written as 60000 ms and then 5 is 5 at once.

## The Trend (TR-2)

`telemetry-recorded-traces-checks` reads real recordings through
`RecordedTraces` and the program's one reader, with no window or device: the
runs and their words, a short value read whole, a failed read as a gap, the
16-value bound in the Trend's words, a run switched, the saved Trend of this
version and of versions 1 and 3, a long run read as buckets with its extremes
kept, a state as its changes and its enum names, a zoomed view read in full
and merged in order, and a run followed as it is written and then ended. With three runs
of 3, 8,192 and 8,192 values, the middle one in two sessions: all four are offered, each
opens with its own values, a value of one is laid over another and stays, every run is
drawn on one axis, and a Trend saved on the oldest is found again.

`telemetry-history-content-checks <output-prefix>` loads the production
`HistoryContent` and `TracePlot` over a real recording: the run picker and
+ Value at the head of the Plot's one header row, the Trend's words (no Follow
for a finished run, the axis from the run's start, the chip at the right edge
of the view), + Value's filter and tick, a lane, "No readings here", the run
picker's runs and path, Copy path, another run chosen, From another run... with the keys
alone, a second click closing either list, the graph's share of a
760 x 520 and a 420 x 320 dock with the narrow rules, and the empty states. Over full
Watchlists the picker lists every run, and the values of the oldest come into the open
popup once they are read. Over a run that is being written (`LiveRunFixture`), with a list open and its file read twice
more, and with a new session coming above: the same run is marked, the same one is under the pointer of a scrolled
list, Enter and a click take it, and the values of *From another run...* and the one that has the keys stay.

`telemetry-history-multi-checks <output-prefix>` is the analysis journey on a
real recording through native input: four values added with + Value, two in
lanes with their state names, the reference and the end pinned by clicks with
the chip's difference, Measure's statistics from the readings as recorded (a
failed read counted as failed), copy values and CSV, Esc, a level box zoom
and Back, Ctrl+Right to the next change, the curve dialog's k and b with the
readings unchanged, points, the axis switch, x, and the saved Trend restored
after the window closes.

Both save screenshots and a JSON receipt beside the output prefix and reject
Qt and QML diagnostics, teardown included. They are offline: neither sends
device requests or establishes human usability.

## Window checks

`telemetry-qt-client-checks -platform offscreen --plot-drops-check` holds, beside what is dragged onto the Plots, that View names the
values that are read for a closed Plot alone, and none that the Watchlist or an open Plot has too.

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
  then this executable against it. `check_process_lifecycle.py` without
  `--batch` starts it with `--no-read-many`: the Command's lifecycle runs on a
  device that reads one Field per request and binds its session with its first
  TEQ1 request, the Batch's on one with ReadMany and Batch.
- `measure_watchlist.py` (WL-6) measures the Watchlist at 32, 256 and 1024
  values, scalars or mixed, at 1 s, 250 ms and continuously, through
  `--watch-measure` against the device's `--watch-load` profile, and writes
  `results.json` and a Markdown table; it is not in `run_all.py`, since it takes
  minutes. `--rows 1024` limits it to one size; `--scroll` also moves the list
  through all its rows and back, 40 px every 16 ms, while it measures. The
  numbers and what they mean are in [WATCHLIST_SCALE.md](../doc/WATCHLIST_SCALE.md).
- `measure_stamps.py` (PL-2) measures how late a reading's time stamp is against
  the device's own clock: the rich demo device's `waves/Ramp` grows with its
  time, so a reading stamped late sits above the ramp's line by its delay.
  Through `--stamp-measure` it watches 16 waves at 10 and 100 ms (`--interval`
  to choose), each with the Plot drawing them and without, and reports per run
  the reply's stamp (what the Plot draws at) and the request's: p95, p99, the
  worst, and how many readings were more than 5 ms late; `results.json` and a
  Markdown table. Qt's `bin` must be on `PATH`. Not in `run_all.py`. The first
  numbers are in the ROADMAP's PL-2 row.
- `telemetry-history-measure <output dir> [--curves 16] [--rate 100]
  [--backlog 600] [--seconds 20] [--span 0] [--headless] [--digest]` (LP-1,
  TR-2) measures Trend's Follow: a recording of N curves at a rate, its
  backlog written first, a live tail written while the production
  RecordedTraces and window follow it (the whole run in view, or the last
  `--span` seconds), and each refresh's wall time and GUI-thread time, the GUI
  thread's and the process's load printed as a JSON line. `--digest` hashes 76 reader results over a fixed recording, to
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
- `--start-keys-check` goes through the start card and the connection panel with the
  keyboard alone, five projects and eight TCP devices in their lists: Tab stops at every
  row in the order it is read, with a frame and scrolled into sight, and at nothing that
  lies hidden under the card; Enter connects, removes on × and goes into a method's form.
  A key held down does it once, and after the last × the keyboard is on New project…. A
  press on a button cut by the card's edge does not move the card, so its click is not
  lost. One of the devices listens on localhost and
  is stopped again: the card marks its row, now the first, and no other, also after
  attempts from the header. A click in the panel's Recent selects and closes the panel at
  once. With an item beneath it that counts what reaches it, a second press at the same
  place connects and does not reach it; one beside, a row lower or too late does.
- `--window-words-check` holds what the window says: the Log's filter through two changes
  of its width; a project named "R&D bench" and a step to undo in the menus; the reasons
  of the commands that are off while the Watchlist is polled, in the palette with the
  pointer going from row to row and on Files' Project settings; Enter on every kind of
  problem and on an unknown one; a file and two chosen for download after the connection
  ended; and a file asked for by its place in the list of an earlier connection, for
  download and to be opened, refused once another device is connected.
- `--bottom-panel-check` drives the actual Problems and Log panels: current
  problem counts, navigation from the status bar, filtered export captured before
  later log updates, one report of a dropped connection and the selected log row
  retained when a new event arrives. It uses isolated settings and localhost.
- `--log-and-problems-check` goes through everything a person can do with the Log and
  with Problems (SH-1), each line of its output under the number of its point: the
  mouse, the menus and the keys of both panels, Clear and its undo beside the
  window's own Ctrl+Z, a saved log from the window and from a floating dock, the
  status bar's counts, the docks' titles, what is kept nowhere. Then on the
  emulated device and on one with a slow Service: the line of each operation and
  of a Batch, the protocol's terms, a failed transfer tried again and cancelled,
  one tried again on another connection, and a refused write to the device that
  nothing begins again while changes are locked. The panels are the UX library's;
  this holds them to what this window needs of them. Their objects have the names they
  had here, but for `statusProblems`, `problemsButton` now, whose two counts are
  `problemsButtonErrors` and `problemsButtonWarnings` with a `number` each, and
  `saveLogDialog`, `logSaveDialog` now. A row of the Log is opened with the list's
  `choose(row)`, not by its `currentIndex`.
- `--log-lines-check` checks that each Log line names what it acted on (LG-1).
  It needs a project, which the check makes, and connects the emulated device.
  - Saved watched values restored with no device connected are one warning
    line, "8 watched values wait for a device", with the paths in its list,
    and no line per path.
  - When the device connects, a line says what changed: "7 of 8 found on
    Emulated device · 1 is not on it", a warning. Problems keeps that one value
    in place until it leaves the Watchlist.
  - A Command run is one line, "control/Reset  executed", with no pending line.
  - A refused write is one error line with the path, the value, the reason
    and what the device holds.
  - A Service shows its request and its answer.
  - Outcomes whose words read "failed refused…" keep the severity of their kind.
  - Main.qml and ViewerDock.qml read no outcome words and run no regular
    expression.
  - After a reconnect with every value present, the line reads "All 7 watched
    values found on Emulated device".
  - `--screenshot` captures the Log at each step.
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
  including Return/Escape cancellation, focus from floating panels and
  suppression of background shortcuts. `--screenshot` captures
  the real discard dialog.
- `--files-only-check` starts disposable Resource peers with missing or malformed
  descriptors. Each stays connected for List and Read, sends no Encoded request,
  and closes through Disconnect; every panel, Plot 2 too, says that there is no
  telemetry. The same native window must emit no QML warning.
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
  one whose device's bytes are not known, behaves as the design says. Then
  the state line (FL-1e): settings.csv the same as the device's, then saved
  in the project with a byte that differs; the menus' and the Save
  pictogram's words; the `≠` on its Device and Project tree rows with their
  words; `.device-bytes` absent from the Project tree; the copy opened from
  the Project tree as the device's file, in the same tab; the descriptor's
  "Read-only · made by the device's firmware". Last, the firmware changed
  (FL-1f): disconnected, the project's descriptor made an earlier firmware's
  as read an hour ago, connected again - the Log's line, the version kept
  with its record, the copy left, its banner and "! The device's file changed
  after …", Read again through the banner without a question, and the
  version read-only with the banner. It runs the same without `--screenshot`:
  every click waits for the question to finish opening. With `--screenshot`
  it saves the header before and after, the changed descriptor before and
  after it is read-only, the question, the trees' marks and the firmware's
  banner.
- `check_perspectives.py` drives the native perspective checks, then starts a
  separate process with the same isolated settings and layout files to verify
  restoration. The views keep the same session, providers, pending requests,
  unsaved file and Field draft. Failure controls exercise save refusal and
  corrupt layouts; checkmarks must still match the view that remains selected.
- `run_all.py`'s layout steps prepare a non-default layout, restart and expect
  it back, and fall back to the default for a damaged or missing file. A layout
  saved while the Compare dock existed (an open tab beside Batch, or closed)
  still opens as saved, without that dock and without a warning, and is saved
  again without it (CD-1); a layout naming a panel that never existed still
  falls back to the default.
- `check_retired_panels.py` starts the program with layouts that an earlier one
  saved while it had "Your own panel" (`workspace/saved-with-own-panel/`): closed,
  a tab in front or behind, docked by itself, floating alone or with Batch. As the
  start's arrangement and as another perspective's, without a project and in one,
  every other panel must be in its place with the same tab in front, no empty
  place or window may stay, and the next save no longer names the panel.

These are programmatic window and process checks. They complement interactive
inspection; they do not establish human usability, multi-monitor/DPI behaviour,
screen-reader behaviour or physical transport timing.

## A device on a serial port: `telemetry-serial-checks`

No port of the computer is opened, but for `board`: the ports are the SDK's bench
(`tests/serial_port/bench` there), plugged in and pulled out, taken, forbidden or slow to open,
every byte on its way as long as the baud rate says. While one exists its ports are those of
the computer. `serial/EmulatedBench.hpp` puts the emulated device behind them, served as a
board's firmware serves it: whole COBS frames, the SDK's profile files, and a new session at
each list of files from the start. The port itself, its words, the framer and the list of the
ports are checked in the SDK, with the same bench. Each part is an argument; without one all
run.

- `method`: labels, folder names, one spelling of a port, stored settings of a wrong
  kind refused.
- `form`: the list found again on opening, the only USB port offered once and never
  over what was typed, both fields by mouse and by keys, a wrong baud rate, no port.
- `offer`: the form opened again once the ports are known. The port it offers is the one
  Connect uses, and a field the user cleared stays empty.
- `session` and `pushes`: the window from Connect to Disconnect - the tree, Details, a
  write, one the device takes a second to answer, the cable out before such an answer,
  the Watchlist, a file, Batch, the cable out and in, Recent, the project opened by the
  program started again. `pushes` is the same with a device that pushes.
- `slow`: a model of about 1,000 Fields at 115,200 baud. What the header, the start
  card, the Watchlist, the Plot and Transfers say of the pace is compared with the
  pace measured.
- `board`: a real board, only when its port is named; not part of the full run. It
  needs a NUCLEO-H7S3L8 with the SDK's `examples/nucleo_h7s3l8/my_device` as it is
  in the repository:

  ```bat
  telemetry-serial-checks board --port COM6 --pictures C:\pictures
  ```

  The thermometer, the setting taken inside its range and refused outside it, the
  Command, the Watchlist, the files listed again and one read, a Batch, the port lost
  and opened again five times, another baud rate. With a build made by
  `FlashMyDevice.bat -SlowSetterMs 1000` it also loses the port in the middle of a
  write: the board carries it out once, and the client neither says it is done nor
  sends it again. `--watch 600` keeps the Watchlist reading for ten minutes. Settings
  are put back at the end. The port is lost by closing it, so the board keeps its
  power; pulling the ST-LINK cable restarts it.

`--pictures <folder>` saves the window on the way. The program draws offscreen by
itself, however it is started; `-platform windows` or `-platform xcb` shows the
windows. The full run covers no real board, driver or cable.

## A drag onto the Plot: `--plot-drops-check`

In the program's own window, where the docks lie under the panels: a value the Watchlist reads and one it does not,
dragged from the Device tree, and one from the Watchlist as a list and as a tree, are drawn and read, the Watchlist is as it was,
its tree keeps the units, and *+ Value* is offered. Plot 2 draws what comes from the Watchlist; what comes from the tree it
refuses in words and leaves the Watchlist as it was. It draws offscreen, however it is started by `run_all.py`: there a drag has
no system to carry it, so that one begins is seen on the row and what it carries is handed to the Plot. The desktop's own
mouse is not touched, and a drag through the window system is not covered.

## An array as a picture: `--arrays-check`

With the emulated device's Rich model, which has a wave of 32 numbers and a spectrum of 64: *Show as a picture* in the row menus
of the Device tree, Details and the Watchlist opens the Arrays tab in front, beside the Plot, with that array and its numbers. In front it is
read again and again; behind the Plot the device gets no request at all, by its own count. A picture being read does not keep a project
from being made, closed or changed. The step typed for each array, line or bars, and the array shown are in the project's file: closed and
opened, in a copy by *Save project as*, not in another project, and back again. A project's file and a layout made as 1.2 had them, without
the tab, open without a word, and the tab opens beside the Plot when it is asked for, not in a window of its own. Alone at 360 px it is whole.
It draws offscreen, as the drops do.

The other checks know the tab too: every View route (`--workspace-check`), the palette's count, the keyboard walk with it in front, the files-only
connection, and the perspectives, where it is one group with the Plot and the Trend.

## Pushes from the device: `check_push.py`

Holds the device's `/telemetry/subscribe.bin` (SDK `doc/DevicePushedValues.md`)
with Python's standard library alone, against the actual Qt socket server.

```powershell
python -B tests/check_push.py --emulator <build>/telemetry-demo-device.exe --output-dir C:/test-results/push-01
python -B tests/check_push.py --emulator <build>/telemetry-demo-device.exe --output-dir C:/test-results/push-02 --no-read-many
```

It starts the Basic model, lists the files (`subscribe.bin` among the SDK's,
before the identity and the device's own), binds the session (through
`session.bin`, or with `--no-read-many` by the first FieldRead), reads the
capability (256 Fields, a push buffer for all of them, Every and Changed),
subscribes Every to two Fields - before any read on a profile device - and
takes its pushes: a growing sequence, both Fields in order, the device's
values. FieldReads sent meanwhile come back with their own ids among the
pushes. A Changed subscription replaces it: everything once, then a heartbeat
every 200 ms. A struct Field is refused; mode 0 ends the pushes. The device's
summary counts them. `run_all.py` runs both.

## The device's TCP boundaries: `check_tcp.py`

Tests the device's actual Qt socket server with Python's standard library alone:
no packages, generator or SDK imports.

```powershell
python -B tests/check_tcp.py --emulator <build>/telemetry-demo-device.exe --output-dir C:/test-results/tcp-01
python -B tests/check_tcp.py --emulator <build>/telemetry-demo-device.exe --output-dir C:/test-results/tcp-02 --no-read-many
```

It starts the Basic model. By default the device has ReadMany and Batch: the
file list must name `session.bin`, `read-many.bin` and `batch.bin`, and every
connection selects its session through `session.bin` first. With
`--no-read-many` the device has neither: the list must name none of the three,
and each connection's first TEQ1 request binds its session. The boundaries
below are the same for both; `run_all.py` runs both.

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

**The device:** the Basic model with ReadMany and Batch, where each new
connection first selects its session with one Resource WRITE. 213 checks:

- A partial Resource LIST followed by a real Descriptor STAT/READ.
- Every split point inside the 32-byte FieldRead header.
- Six FieldWrite header and body split points, with exact success replies.
- Concatenated requests, and unconsumed input retained while the socket transmits.
- A disconnect one byte before a complete Write: no setter is invoked.
- An oversized advertised body: the connection closes before any native mutation.
- A fresh connection after each refusal reads the prior configuration.
- Final native counters: exactly six writes, zero Commands and Services, 44
  requests and one session selection per connection.

**Results:** `summary.json` records the outcomes, the executable and runner SHA-256,
and the scope. The device's stdout and stderr are kept beside it.

**Scope:** these checks complement the SDK's portable `tests/tcp_stream` framing
tests and the program's window checks. They establish no hardware timing, network
throughput or keyboard coverage.

## Saving the configuration: `check_persistence.py`

```powershell
python tests/check_persistence.py --emulator <build>/telemetry-demo-device.exe --output-dir <new external directory>
```

Runs real localhost TCP requests against several device processes, the Basic
model with its configuration file, each connection selecting its session
first. 166 checks, which establish that:

- uncommitted changes do not survive a restart, and an explicit commit does;
- a failed save reports *Failed* without replacing the previous file;
- an invalid document is refused without being overwritten;
- Reset returns to the stored configuration, so Reset followed by Commit keeps it;
- a store whose directory does not exist is refused at start, without creating it.

Mutation counters show that the restarts executed no extra mutation.

**Options and scenarios:**
- `--baseline <older telemetry-demo-device>` also compares the exact default
  Descriptor bytes with a previous build.
- One scenario sends a Commit without reading its reply, then checks the next
  process's state and counters.

**Scope:** this is a host-file example, not a power-loss or hardware test.
