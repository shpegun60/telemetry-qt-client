# Telemetry Qt Client

A universal desktop client for Telemetry devices: connect, find signals, watch
and plot them, change values and configuration, run Commands and Services. It is
built with Qt from the two Telemetry libraries; its window is titled *Telemetry
Client*, and `qt` in the repository and program names says which implementation
this is:

- [telemetry-sdk](https://github.com/shpegun60/telemetry-sdk) — the protocol,
  device model, clients and transports; no GUI.
- [telemetry-ux](https://github.com/shpegun60/telemetry-ux) — the GUI library:
  the Qt Quick panels this program arranges in docks.

The current release is 1.6.0; what it holds and what it leaves for later is in the
[release notes](doc/RELEASE_NOTES.md).

## Start here

1. Install a **Qt 6.12 desktop kit**. For the Windows MinGW build, use the
   matching **MinGW 15.1.0 64-bit** compiler, **CMake** and **Ninja** from the Qt
   installer. Include **Qt Quick 3D**, **Qt Shader Tools**,
   **Qt Quick Timeline**, **Qt Task Tree** (used by Qt's bundled QML asset
   tooling), **Qt Serial Port** (for a device on a serial port) and **Qt SQL with
   the SQLite driver**. Install Git and make it available to Qt Creator. The first
   configuration needs internet access.
2. In Qt Creator, **Open Project** → this folder's root `CMakeLists.txt`.
   Select the installed **Qt 6.12 MinGW kit** and its **Debug** configuration.
   Before configuring, check **Projects → Build & Run**: Qt version **6.12**,
   C/C++ compiler **MinGW 15.1.0**, and CMake generator **Ninja**. A kit's name
   alone does not establish those settings; a kit left from Qt 6.10 or using
   MinGW 13.1 is a different toolchain.

   A kit is reusable: configure the matching Qt/compiler/CMake combination once
   and use it for any compatible project. No Telemetry-specific kit is required.

   The project's shared settings propose **`build/qt612-Debug`** inside this
   checkout (and `qt612-Release` for Release). Creator may show the unexpanded
   `%{BuildConfig:Name}` in the setup wizard; it expands when configuring.
   This keeps Windows compiler paths short. Existing user settings are retained;
   choose a new, short build directory when migrating an older setup. The kit
   supplies Qt, the compiler and Ninja; no terminal environment or
   project-specific kit is required. See [Qt Creator setup](cmake/QtCreator.md)
   if an installer-managed Qt 6.12 kit still selects MinGW 13.1.
3. Configure and build, then choose **`telemetry-qt-client`** as the Run
   configuration and press **Run**. The regular Debug and Release builds leave
   check executables off. Only this client checkout is needed: CMake fetches
   pinned SDK, UX, KDDockWidgets and COBS submodules in `third-party/` if missing.
   The SDK and UX remain independent libraries; no sibling checkout, Python,
   Node.js or separate code-generation step is needed to build the program.

   If Qt Creator remembers an older kit or build cache, choose the current kit
   and a **new, short build directory**. Existing caches keep their compiler,
   library revision and local-source overrides; updating this checkout does not
   replace them. There is no need to delete the old build to start a fresh one.
4. Press **Connect**: on first launch the header has **Emulated device**
   selected, a device built into the program, so there is nothing else to start.
   For a real device, click the selector beside Connect. On the network choose
   **TCP** and enter its host and port (pasting `host:port` fills both). On a cable
   choose **Serial**, its port and its baud rate; see
   [A device on a serial port](#a-device-on-a-serial-port).
5. In the **Device tree**, right-click a Field and choose **Watch** (or a group and
   **Watch this group**); **Ctrl+K** finds an endpoint by name. **Start polling**,
   or **F5** to read once. These window actions first require a project and save
   their terminal Watch results there; Cancel sends no read. Pick a recorded
   Field in **Trend** to inspect its history.
   Double-click a writable value in the Watchlist to change it. An array of numbers has
   **Show as a picture** in the same menu: a wave or a spectrum on the **Arrays** tab.
6. **Device → Emulated device settings…** chooses the emulated device's model
   (Rich, the default, with power, types, actions, edge and waves; Basic; or
   Large, about 1,000 Fields) and changes its inputs (Voltage, Current) while
   connected to it — watch the values follow. The `waves` group is made for the
   Plot and the Trend.

**Disconnect** closes the connection; for the emulated device it also closes the
device.

### A device on a serial port

- **Port:** the list shows the ports present now with their descriptions, USB ones
  first; an ST-LINK is "STMicroelectronics STLink Virtual COM Port". It is looked
  up again each time it opens. A port that is not there yet can be typed: `COM6`,
  `/dev/ttyACM0`. The only USB port present is filled in; nothing connects by
  itself.
- **Baud rate:** 115,200 unless the device says otherwise; the list has the usual
  rates, and any from 1,200 to 4,000,000 can be typed. The other end must have the
  same rate and 8 data bits, no parity, 1 stop bit, no flow control.
- **On Linux** a port usually belongs to the group `dialout`. The program says so
  when you may not open it: `sudo usermod -aG dialout $USER`, then log out and in.
- **What a line can carry:** 115,200 baud is about 11 KB a second. The header shows
  how much of the device's description is read while it connects, the Watchlist's
  status the pace it reaches when that is slower than asked, and Transfers the rate
  and the time left. A higher baud rate, when the device offers one, helps all three.
- A pulled cable, a port another program holds and a device that does not answer
  are each said in words. **Reconnect** works once the cable is back.
- **A board to try it with:** the SDK's
  [NUCLEO-H7S3L8 example](https://github.com/shpegun60/telemetry-sdk/tree/main/examples/nucleo_h7s3l8/my_device)
  has one file for your own values, and `FlashMyDevice.bat` builds and writes it.
- From the command line: `telemetry-qt-client --serial COM6`, with `--baud 921600`
  for another rate. Like `--host`, it selects the device; `--connect` connects too.

## The window

- **Header:** the selector, which shows where the program connects
  ("Emulated device", "TCP · 192.168.1.10:5577", "Serial · COM6 at 115,200 baud")
  and opens a panel with **Recent** connections and **New connection**: the
  connection methods with each one's own settings; one **Connect** button, **Cancel** while connecting,
  **Disconnect** while connected; the connection state (an error says why, with
  **Retry**), a polling indicator with **Stop**, and the **Read-only** /
  **Changes allowed** switch: writes, Commands and Services stay off until you
  allow them. Nothing connects by itself: at start the last successful connection
  is only selected.
- **Docks in Measure:** Device tree and Files share the left stack; Plot, Trend, Viewer and,
  once it is asked for, Arrays share the centre; Details is on the right. Watchlist, Problems,
  Transfers and Log share one bottom stack. Drag, tab, float or close them;
  **View** reopens them. Existing saved arrangements are retained; use
  **Reset perspective** to adopt these defaults.
- **Device tree and Details:** clicking an endpoint, pressing Enter or choosing
  **Show details** reveals its editor. Reopening the current endpoint preserves
  its input. Choosing another endpoint with changed or invalid input asks whether
  to discard it; Cancel keeps the input and selection, and nothing is applied
  automatically. Watch boxes and file tabs have independent selection.
- **Types before Read:** Details shows the selected Field's type, access, byte
  size and expandable definition immediately. Selection and definition expansion
  send nothing; **Refresh** reads its value. Boolean editors offer `false (0)` /
  `true (1)`. Enum choices include exact numeric codes and **Enter code…** keeps
  unknown codes editable. Float input stays separate from the prepared
  **Encoded** value when it differs (`0.1` can become `0.100000001` in F32); this is not an applied
  result. Command/Service requests use the same typed editors. Service Details
  keeps its request and response visible without unrelated Command outcomes.
  Device navigation uses **Name / Value / Type / rw** columns sized to what
  they show, as descriptor.bin and values.bin do; Value is there only while
  previews are on, and when names run short Access, then Type give way rather
  than the tree scrolling sideways. Groups are DemiBold with their count at
  the right; a folded struct shows `{Gain 1, Enabled true, …}`. A struct, its
  members and a write-only Field keep a disabled watch box that says why.
  Details uses **Name / Value / Type**, with compact access/read state and
  contextual help; when changes are off it says so in words, with Allow
  changes. A Service response no longer squeezes its request editors.
  Field access uses `r-` / `rw` / `-w` / `--`, like Device files; full access
  words and read errors remain in tooltips. Slow tree previews have no age
  column or routine TTL-stale label; session changes still invalidate values.
- **A question before a Command.** A firmware may say of a Command or a Service that a person is to be asked first, and
  why. *Execute*, *Call*, Ctrl+Enter and *Execute Batch* then ask in its words: "Run SetSpeed on Pump 3? The drive changes its
  speed at once." A Batch asks once, before it starts, about all in it that want it. **Cancel** has
  the keys, and for as long as a double click takes the question takes no press. What goes at **Run** is exactly what
  was asked about, on the device that was named; where that is another thing by then, nothing is sent and the line says why. It
  guards against a slip of the hand and is no lock. The emulated device shows it: `actions/SetSpeed` and `actions/Reset`.
- **Numbers as a person reads them.** A firmware may say how many digits after the point are enough: 230.1 V where 230.1234 was read.
  The emulated device shows it in `power/metrology`.

  | | |
  | --- | --- |
  | **shown so** | the rows of the Watchlist, with *Min*, *Max* and *Mean*, and of the Device tree, Details, the Batch, the chips of the Plot, its *Measure*, and the cursor over an array |
  | **whole** | the tooltip of each of them, an editor, what is typed, *Copy* and a copied table, limits, the Log and Problems, a saved set of values, a recording with the Trend and its list, every export, and the values of a file in the Viewer |

  A value near a limit is shown whole where it would read on the other side of it. Of a firmware that says nothing every digit is shown,
  as before.
- **Preview values:** the Device tree reads visible scalar Fields and expanded
  aggregates slowly through the existing connection. It never selects an editor
  or replaces a draft. Its toggle starts off; reading in the background is
  the user's choice.
  Ordinary previews have a 5-second refresh age and at least 500 ms between
  attempts, one pending request and a bounded cache. Hidden panes, collapsed
  aggregates and metadata search stop new demand. Large values say **Open
  Details**; previews are not a guaranteed sampling rate or a Watch recording.
- **View → Perspectives:** **Measure** (Ctrl+1), **Files** (Ctrl+2) and **Diagnose**
  (Ctrl+3) keep separate dock arrangements. Files gives the Viewer more room;
  Diagnose opens history and current problems below the work area. Moving or
  floating a panel in one does not rearrange the others. **Reset perspective**
  restores only the current arrangement. Closing the window saves it, and the
  next launch restores the last chosen perspective. Switching keeps the same
  connection, watched Fields, drafts and open files; nothing connects by itself.
  The active project owns the saved arrangements; without a project, placement
  stays in memory unless an explicit `--layout-file` was supplied.
  The window can grow if the target arrangement needs a larger minimum size.
  A failed save or restore leaves the prior perspective selected and reports a
  warning in Problems. The Log keeps its details.
- **Files-only connection:** if Resource works but the Telemetry descriptor is
  absent or invalid, the connection stays open for Device files. The header says
  **Files only**; its Details link explains the limitation. List and Read remain
  available, while endpoint reads, polling and mutations stay off. **Disconnect**
  closes this connection too.
- **View → Command palette…** (Ctrl+Shift+P) finds window commands and panels by
  name. Type a few words, use Up/Down and Enter, or click a result. Escape closes
  it. One or two letters find the panel that begins with them; a match in the name
  comes before one in the category. Where nothing is
  found the nearest names stand under *Similar*, `zmin` for *Zoom in*: Enter runs none of
  them until you have gone to it with Down. Unavailable commands stay visible with an explanation. Panel results open
  the existing panel; they do not close it when it is already open. Searching
  does not connect, read or execute anything. **Ctrl+K** still finds endpoints.
- **Watchlist:** like Live Expressions, with writing — one row per Field, values
  live while polling, a writable value changed in its own row. Only Fields are
  watched. The interval is one value for the list, in ms; 0 reads continuously at
  low priority, and writes always go first.
- **Arrays:** one array of the device as a picture, live or held with **Pause**: samples as a
  line, a spectrum as bars. Type under the graph what one step of it is (`0.1 ms`, `1/6400 s`,
  `50 Hz`), since a device does not say it; until then the axis has each number's place.
  The project keeps the step, line or bars and the array shown. **Copy** puts the numbers on
  the clipboard for a spreadsheet, each with its place. The device is asked only while the
  tab is in sight.
- **Trend:** saved Watch history, available offline. Add up to 16 recorded Fields
  from one run/session, with stable colors and independent visibility. Curves
  share a time axis and a linear Y axis; there is no automatic normalization.
  use the wheel or **+ / −** to zoom, drag to pan, or **Fit / Home** for the full
  range. Hover for each visible series' exact stored value and status. **Follow latest**
  reads newly committed history; it does not send device requests. Panning or
  zooming pauses following. Gaps stay visible. See [Watch history](doc/HISTORY.md)
  for storage, precision and query limits.
- **Projects:** a project is a file, `bench-a.tproj`, inside the folder that
  holds its recordings and files. **File → New project…** asks for a name and a
  location and shows the file it will make; **Open project…** opens a `.tproj`
  again with its local documents, watched Field names, interval and layouts.
  Opening a project never connects, reads a device, starts polling or resumes a
  write. **Project settings…** renames the file; the folder keeps its name. A
  project from an earlier version (a folder with `.telemetry/project.json`) is
  converted once, after asking. **Recent projects** (File, the Start card,
  Files) reopens one; **Close project** leaves the window as without one;
  **Save project as…** copies it to a new folder, recordings in or out, and
  opens the copy.
  `telemetry-qt-client <project>` and
  `--project <project>` open one at start, by its file or its folder. See
  [Projects](doc/PROJECTS.md) for the format and ownership rules.
- **Files** (a tab beside Device tree; **View → Files**): two independent sections,
  **Project** for local files and **Device** for the remote file list.
  - Working files are kept in the chosen project, in `devices\<device>\` under
    their device paths. A device that serves an identity file gets a folder named
    `<name> [<id>]`, which follows it across connections and is renamed with it;
    any other device's folder is named after the connection in plain text
    (`TCP 192.168.1.10 port 5577`). The application asks for New/Open project
    before opening or downloading a device file; it has no app-data or temporary
    working-copy fallback. **Device → Show downloaded files** opens it.
  - Local files have format icons and open with Enter or a double-click. Opening
    a file outside the project imports a separate copy into `imports/`, in the
    background with progress and Cancel; edits leave the original untouched.
  - **Download…** saves the selected readable files, or the current one, byte for byte:
    one file through a save dialog, several into a chosen folder under their
    device paths. It starts in the project's `files` folder. Files that are in the
    chosen folder already are asked about, once for all of them. The folder of the
    project's copies is not one to download into: **Open** reads a file there.
  - **Open** reads the file into the device's folder and shows it in the
    **Viewer**. The latest read of each file stays there. The Viewer is a tab
    beside Trend with one tab per file. The file's tab appears at once
    and follows the read, with a Cancel button.
    - A CSV opens as a table, text as text, anything else as hex. A switch
      chooses between the views the file has.
    - **Hex** shows 8, 16 or 32 bytes a row by width, with a text column and an
      inspector (integers, floats, bits, UTF-8, time in either byte order).
      - Selecting works with the mouse and with Shift and the arrows.
      - **Ctrl+F** finds text, hex bytes, an integer or a float; **Ctrl+G** goes to
        an offset (`0x1F4`, `500`, `+16`, `end-16`); **Ctrl+E** selects a block.
      - **Ctrl+C** copies, **Ctrl+Shift+C** copies as hex, a C array, Base64 or an
        offset; a right click has the same.
    - **Open in another program**, **Show in folder**, **Reload** and **Close**
      are on the tab.
    - **Ctrl+W** closes a tab, **Ctrl+Tab** moves between tabs, and a middle
      click closes one.
  - The emulated device serves its identity and demo files after its protocol
    files: a log, a settings table, a 1 MiB capture and a note. Its id is derived
    from this computer; its name can be changed in **Device → Emulated device
    settings…** and reaches the client on the next connection.
- **A Qt program of your own:** **Device → Your own Qt program…** makes a small Qt project for the
  connected device, with the Fields of the Watchlist and a plot in its window, and shows later what a
  new firmware changed for the programs you have. It needs Python 3.10, Qt 6.12 and the Telemetry libraries
  on this computer and says which of them is missing. The programs are yours and know nothing of
  this client; everything can be done by hand too. See [the window](doc/OWN_PROGRAM_WINDOW.md).
- **Status bar:** the connection, the Watchlist's last result, running transfers
  and the current error/warning counts. Click progress to open **Transfers**, or
  the counts to open **Problems**. **Log** keeps event history, with filtering,
  Copy, Save as and Clear, which can be undone; clearing history does not dismiss
  current problems.

The design and its next steps: [doc/WINDOW_DESIGN.md](doc/WINDOW_DESIGN.md).

## The project

One CMake project, in subdirectories:

| Directory | What it holds |
| --- | --- |
| `app/` | The program: `main.cpp`, `App` (its setup), `Main.qml` (the window) and the one `CMakeLists.txt`. The rest is by topic, the C++ and the QML of a topic together |
| `app/workspace/` | Actions, menu bar, command palette, status bar, saved layouts, dock bars, the settings kept for the view (zoom, protocol terms, columns), About |
| `app/project/` | The `.tproj` project: New, Open, conversion, import, Save as, recent projects, and their dialogs; the device's descriptor and Modbus map kept in it |
| `app/files/` | The Files dock, the Viewer's dock, the project's files, write back to the device, transfers |
| `app/recording/` | Recording to the project, and the Trend that reads it |
| `app/connection/` | The connection panel, the recent connections, Disconnect, the `ConnectionMethod` base class, the list `Methods.cpp`, and one directory per method (`tcp/`, `serial/`, `emulated/`) with its class and its QML |
| `app/device/` | The Device tree, Details, Batch, endpoint selection, rename |
| `app/watch/` | The Watchlist, the Plots, the Arrays tab, the polling chip, the range warning |
| `app/diagnostics/` | the docks of Log and Problems; the panels and the status bar's counts are the library's |
| `app/program/` | "Your own Qt program": its window, the words of its states, and the models that ask the script, look for what is needed and keep the list of programs |
| `app/TelemetryControls/` | The program's own controls, the QML module of that name |
| `demo-device/` | The emulated device: a library the program builds in, and `telemetry-demo-device`, the same device without a window in a process of its own, for a client you write and for the checks |
| `tests/` | `telemetry-qt-client-checks`, which drives the real window, and the Python checks that start the windowless device. The C++ checks and QML fixtures lie in directories by the same topics |
| `third-party/` | Permanent, versioned SDK, UX, KDDockWidgets and COBS source checkouts; see [dependency development](third-party/README.md) |
| `cmake/` | The libraries (`TelemetryDeps.cmake`), the docking (`KDDockWidgets.cmake`) and the Windows build-path check (`BuildPathLength.cmake`) |
| `doc/` | Documents for use, designs in force and records; [doc/README.md](doc/README.md) lists them |

### Editing the program in Qt Creator

The Projects view follows the disk: each target stands in the directory of its
`CMakeLists.txt`, and its files stand in their directories below it.
`telemetry_qt_client_lib` in `app/` is the program itself, by the topics of the
table above; it is a library because the checks link it too, and
`telemetry-qt-client` beside it adds `main.cpp`. The dependencies appear under
`third-party/`. A check that compiles sources of `app/` shows them under
**Other Locations**. These are the actual editable source files, not copies
from a generated build.

`tests/` is in this view only in a build with the checks
(`TELEMETRY_CLIENT_BUILD_CHECKS`), and its Python files are in no target: the
**File System** view shows them all in any build.

`app/main.cpp` is the executable entry point; `app/App.cpp` assembles the
program, and `app/Main.qml` defines the window's content.

After changing C++ or QML, **Build** (Ctrl+B), then **Run** (Ctrl+R), which
offers the client alone; add `telemetry-demo-device` or a check under
**Projects > Run Settings > Add**. QML is embedded as resources, so a source
change needs a rebuild. A new file goes into the directory of its topic and into
`app/CMakeLists.txt`: C++ in `client_app_sources`, QML in `client_module_qml`;
connection methods have `client_methods_sources` and `client_methods_qml`. Its
resource path is its path below `app/`. CMake then updates the IDE tree and the
executable resources.
Library sources are editable under `third-party/`, with independent Git histories.
Create a branch in the relevant submodule before changing it; commit the library
first, then update its recorded revision in the client. Existing independent
checkouts can still be connected with the explicit overrides below.

Options:

- `TELEMETRY_CLIENT_EMULATED_DEVICE` (ON) — build the emulated device in, and
  `telemetry-demo-device` beside the program. OFF leaves no device code in the
  program, and the device list has no entry for it.
- `TELEMETRY_CLIENT_SERIAL` (ON) — the Serial connection method. It needs the
  kit's Qt Serial Port module; without that module configuring stops and says so.
  OFF leaves the method and the module out, and the device list has no entry for it.
- `TELEMETRY_CLIENT_BUILD_CHECKS` (OFF) — the checks, and the load profile of
  `telemetry-demo-device` they use; enable it in a separate verification build.
- `FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK`, `FETCHCONTENT_SOURCE_DIR_TELEMETRYUX` —
  use different explicit local checkouts instead of the submodules.
- `FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS` — a local KDDockWidgets source.
- `COBS_ROOT` — an explicit COBS checkout, the framing on a serial line, instead of
  the submodule. Not used with `TELEMETRY_CLIENT_SERIAL=OFF`.

The default Creator workflow uses the installed kit. There is no automatically
imported preset that requires a compiler in the system `PATH` before selecting
that kit. An optional [CLI preset example](cmake/README.md) is available for
already configured command-line tool environments. Dependency sources live in
`third-party/`, outside all build directories. Their binary
outputs live in the short `sdk/`, `ux/` and `kdd/` directories inside each build.
Cleaning a build therefore leaves library sources and edits intact. Git submodule
revisions are the default pins. Remove old `TELEMETRY_*_GIT_TAG` cache entries
when switching to this layout: a conflicting cached revision stops configuration
and leaves the library checkout unchanged. Explicit source-directory overrides
remain available for library development.

From a Windows PowerShell terminal, select the same Qt-provided tools as the
Creator kit. The paths below are **examples** for an installation in `C:/Qt`;
adjust them to your installation. Put this compiler before any MSYS2 compiler
on `PATH` so CMake does not mix toolchains:

```powershell
$qtRoot = 'C:/Qt/6.12.0/mingw_64'
$qtTools = 'C:/Qt/Tools'
$cmake = "$qtTools/CMake_64/bin/cmake.exe"
$env:PATH = "$qtRoot/bin;$qtTools/mingw1510_64/bin;$qtTools/Ninja;$qtTools/CMake_64/bin;$env:PATH"
& $cmake -S . -B build/qt612-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug `
  "-DCMAKE_PREFIX_PATH=$qtRoot" `
  "-DCMAKE_CXX_COMPILER=$qtTools/mingw1510_64/bin/g++.exe"
& $cmake --build build/qt612-debug --target telemetry-qt-client
& './build/qt612-debug/telemetry-qt-client.exe'
```

Use `-DCMAKE_BUILD_TYPE=Release` with a different build directory for an
optimized build. On other platforms,
select the supported Qt 6.12 desktop toolchain and pass its prefix when Qt is
not already discoverable by CMake.

To develop against a different library checkout instead of `third-party/`,
set explicit paths. For example, after setting up the tools above, use a
separate build so the normal build remains available. These paths are examples;
no particular sibling layout is required:

```powershell
& $cmake -S . -B build/local-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug `
  "-DCMAKE_PREFIX_PATH=$qtRoot" `
  '-DFETCHCONTENT_SOURCE_DIR_TELEMETRYSDK=C:/src/telemetry-sdk' `
  '-DFETCHCONTENT_SOURCE_DIR_TELEMETRYUX=C:/src/telemetry-ux'
& $cmake --build build/local-debug --target telemetry-qt-client
```

Each library retains its own Git history. Local edits in the chosen source
directory are used by the build, including edits in the default `third-party/`
checkouts. CMake preserves them. Existing source overrides remain in a build's
cache; use a new short build directory when returning to the documented defaults.

### Giving the program to others

What Qt needs beside `telemetry-qt-client.exe` is gathered by `windeployqt`, as for any Qt program. **The folder `own-program` beside it goes
along too:** the build puts it there, and *Your own Qt program* asks the scripts in it. Without it that window says that Python gave
no answer; everything else works.

## Checks

The normal app build does not require Python or Qt Test. For checks, enable
`TELEMETRY_CLIENT_BUILD_CHECKS` in a separate build. This requires Qt Test from
the same kit. With the terminal tools above:

```powershell
& $cmake -S . -B build/verify -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DTELEMETRY_CLIENT_BUILD_CHECKS=ON "-DCMAKE_PREFIX_PATH=$qtRoot"
& $cmake --build build/verify
& "$qtTools/CMake_64/bin/ctest.exe" --test-dir build/verify --output-on-failure
```

CTest runs the registered tests: the emulated-device model, storage, native
history, the Serial method and others. The full suite also drives window, TCP and
process-lifecycle journeys.
It requires **Python 3.11 or newer**, using only its standard library:

```powershell
python tests/run_all.py --build build/verify --output-dir C:/telemetry-check-results/new-run
```

On each pull request GitHub builds the client whole, on Windows and on Linux, and runs what needs no desktop
([tests/README.md](tests/README.md#on-github)); the full suite on a desktop stays with whoever makes a release.

The output directory must be new and outside the source workspace; the path
above is an example. These checks use disposable emulated devices and change
their state; do not direct them at physical hardware. Run from the same Qt tool
environment so the executables can find the matching Qt DLLs and SQLite plugin.

| Check | Run |
| --- | --- |
| Everything below, in one command | `python tests/run_all.py --build <build dir> --output-dir <dir>` |
| Every visible string in QML and JavaScript goes through `qsTr` | `python tests/check_strings.py` |
| One place says what a device is called; who takes the name from the connection himself stands in a list, with why | `python tests/check_device_names.py` |
| "Your own Qt program": every state with its words and its buttons, the keys, and no word cut at three widths; `--pictures <dir>` keeps a picture of each | `telemetry-own-program-window-checks -platform offscreen` |
| Dependency initialization, version pins and preservation of staged/unstaged library edits | `python tests/check_dependencies.py --output-dir <new dir outside the source checkout>` |
| No object of the build is deeper than the Windows build-path guard records (`cmake/BuildPathLength.cmake`) | `python tests/check_build_paths.py --build <build dir>` |
| The project's tree in Qt Creator, read from CMake with the checks off and on: no folders the disk does not have, no source outside a target; the slow load profile only with the checks | `python tests/check_project_tree.py --build <build dir>` |
| First run: the emulated device on the start card, one click connects, its window from the Device menu, an input reaching the device, a model chosen there (Rich, Large, then Basic again) reconnecting with the window open, the Rich model's slow and failing Services, Disconnect closing it | `telemetry-qt-client-checks --demo-device-check` |
| The selector and its panel: nothing connects at start, every method's form opens, missing settings named, `host:port` pasted or typed, Recent keeps an entry this build cannot use and survives a restart | `telemetry-qt-client-checks --connection-check --port <port of telemetry-demo-device>` |
| The start card and the connection panel with the keyboard alone, the device that failed marked and no other, a double click in Recent | `telemetry-qt-client-checks --start-keys-check` |
| Log and Problems: everything a person can do with them, one log in the window, a Batch's line, a transfer cancelled or tried again on another connection | `telemetry-qt-client-checks --log-and-problems-check` |
| What the window says: the Log's filter at every width, an & in a name, why a command is off, where each problem leads, a download refused after its dialog | `telemetry-qt-client-checks --window-words-check` |
| A device on a serial port, on ports inside the check at a real line's pace: settings and refusals, the port taken, absent, silent or pulled out, a driver that does not answer, the form, a whole session, a slow link; on Linux the computer's own port code over a pseudo-terminal | `telemetry-serial-checks [method] [looking] [link] [form] [offer] [session] [pushes] [slow] [pty]` |
| Shared menu/toolbar Actions, keyboard shortcuts, disabled commands and every panel's registry entry | `telemetry-qt-client-checks --workspace-check` |
| The project file in its folder, New's refusals, rename, one writer; conversion of earlier projects; Save as (exclusions, Cancel, a failed read, a deep target); asynchronous import and cancellation | `telemetry-project-state-checks`, `telemetry-project-migration-checks`, `telemetry-project-copy-checks`, `telemetry-project-import-checks` |
| Recent projects: one list for two windows, a file another program holds, a drive that does not answer | `telemetry-recent-projects-checks` |
| Where a new project goes: the disk asked once the typing rests, never in the window's thread | `telemetry-project-plan-checks` |
| Exact recording, rollback, bounded storage, readonly ranges and historical presentation | `telemetry-watch-recording-checks`, `telemetry-recorded-traces-checks`, and telemetry-ux's `tests/recording` |
| Real TCP recording, accepted Stop/disconnect, visible storage refusal, and a recording that goes on after a break with the same device alone | `telemetry-watch-recording-checks` |
| Native Start/project choice, Cancel, preserved Fields, Stop/commit and Close/drain | `telemetry-qt-client-checks --recording-window-check` |
| Closing the window while another program holds the recording's file: said with the time, waited for, Close now, or the loss said first | `telemetry-qt-client-checks --close-while-saving-check wait`, `now` and `lost` |
| What the device says for a person: asked before a Command and before a Batch, nothing sent without *Run*; decimals in the rows, whole in the tooltip and where it is copied | `telemetry-qt-client-checks --question-check` |
| Closing the window while the device has not answered a write, a Command, a Service or a Batch: waited for, asked about, open when the answer is lost | `telemetry-qt-client-checks --close-during-call-check` |
| Closing the window over several things at once - a file being written, an answer awaited, a document not saved, the project's file gone, a recording: each asked about once, Cancel takes the answers back | `telemetry-qt-client-checks --close-together-check file+call+document+missing+recording+held` |
| New and Open with typed input, the conversion question, rename, the hidden project file, imported/local documents, restoration and path-safe file navigation | `telemetry-qt-client-checks --project-check` |
| A project open in another window, given at start: refused in its own small window, no main window | `telemetry-qt-client-checks --project-start-check` |
| Recent projects (a file gone, Remove), Close project, the Start card's projects, Project file missing and Close without saving, the remembered connection, Save project as (the copy opened, Cancel, from Project file missing) | `telemetry-qt-client-checks --project-check` |
| A double click on a recent project opens it and nothing else, whatever comes under the pointer | `telemetry-qt-client-checks --recent-double-click-check` |
| Real TCP watch-name restoration, schema change, preserved drafts, missing documents and no automatic polling | `telemetry-qt-client-checks --project-presentation-check` |
| Missing and invalid descriptors: files remain readable, no endpoint requests, a real Disconnect, no QML warnings | `telemetry-qt-client-checks --files-only-check` |
| The lifecycle of a device's files: the Files explorer's buttons always shown, each disabled one saying why; a changed descriptor copy said in words, values.bin beside it still read; the connection's own files read-only with their reasons, a broken copy restored; reading over a saved copy asks first | `telemetry-qt-client-checks --file-lifecycle-check` |
| What is asked before a device's file takes the place of one here: several opened at once, edits not saved, downloads into a folder that has the files or of the project's copies | `telemetry-qt-client-checks -platform offscreen --file-questions-check` |
| The Viewer's tabs: every way to change and to close one, each key once, the menu of a tab, a file on its way to the device, the tabs of a project that 1.6.0 saved; the shared height of *Files*, *Cancel all*, *Write anyway*, the status bar, *Show downloaded files* | `telemetry-qt-client-checks -platform offscreen --viewer-tabs-check` |
| Independent perspectives, drafts and pending requests across switches, failed saves/restores, and the chosen view after a separate-process restart | `python tests/check_perspectives.py --client <telemetry-qt-client-checks> --output-dir <dir>` |
| Read, edit, write, Command and Service; a second TCP client refused; reconnect keeps the change | `telemetry-qt-client-checks --smoke-test --port <port of telemetry-demo-device>` |
| 65 watched Fields in portions, Stop, individual reads, reconnect | `python tests/check_watchlist.py --emulator <telemetry-demo-device> --client <telemetry-qt-client-checks> --output-dir <dir>` |
| Ordered Mixed Batch, and refusal on devices without it | `python tests/check_batch.py …` (same arguments) |
| The device process exits after a Command or Batch: OutcomeUnknown, recovery, no replay | `python tests/check_process_lifecycle.py …` (add `--batch`) |
| The device's TCP boundaries, with ReadMany and Batch and without ReadMany | `python tests/check_tcp.py --emulator <telemetry-demo-device> --output-dir <dir> [--no-read-many]` |
| Configuration persistence of the device | `python tests/check_persistence.py --emulator <telemetry-demo-device> --output-dir <dir>` |
| The layout comes back after a restart; damaged or missing files fall back to the default; the title-bar float button | `--prepare-layout`, `--expect-layout restored\|default`, `--title-bar-check` with `--layout-file` |

## Adding a connection method

A method is one subclass of `ConnectionMethod` with its own settings form: a new
directory under `app/connection/`, one line in `app/connection/Methods.cpp`, its files
in `app/CMakeLists.txt`. The window, Recent and the other methods do not change.
What the base class assumes, the unusual links it was checked against, and the
SDK side (links and framings) are in
[doc/CONNECTION_METHODS.md](doc/CONNECTION_METHODS.md).

## Licence

This repository is MIT. The built program carries two parts with stricter terms:

- KDDockWidgets, the docking: GPL-2.0-only or GPL-3.0-only, or commercial from KDAB;
- Qt Canvas Painter, a part of Qt that draws the curves of the Plot and the Trend: GPL, version 3, or a bought Qt.

Using the program inside your organisation is not restricted. Giving the built program to others means the GPL, version 3,
or both licences bought (a summary, not legal advice). A program of your own over the UX library alone has no
KDDockWidgets in it, and [can be built without Qt Canvas Painter](https://github.com/shpegun60/telemetry-ux#licences).
