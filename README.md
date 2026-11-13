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

## Start here

1. Install a **Qt 6.12 desktop kit**. For the Windows MinGW build, use the
   matching **MinGW 15.1.0 64-bit** compiler, **CMake** and **Ninja** from the Qt
   installer. Include **Qt Graphs**, **Qt Quick 3D**, **Qt Shader Tools**,
   **Qt Quick Timeline**, and **Qt SQL with the SQLite driver**. Install Git and
   make it available to Qt Creator. The first configuration needs internet access.
2. In Qt Creator, **Open Project** → this folder's root `CMakeLists.txt`.
   Choose the **Desktop Debug** (`debug`) preset and the Qt 6.12 MinGW kit.
   Before configuring, check **Projects → Build & Run**: Qt version **6.12**,
   C/C++ compiler **MinGW 15.1.0**, and CMake generator **Ninja**. A kit's name
   alone does not establish those settings; a kit left from Qt 6.10 or using
   MinGW 13.1 is a different toolchain.

   A kit is reusable: configure the matching Qt/compiler/CMake combination once
   and use it for any compatible project. No Telemetry-specific kit is required.

   Keep the preset's short build directory, **`build/qt612-debug`**. Qt Creator's
   long kit-named default can exceed Windows compiler path limits in this
   workspace. The preset supplies the build directory, not a machine-specific
   Qt installation path; the selected kit supplies Qt and the compiler.
3. Configure and build, then choose **`telemetry-qt-client`** as the Run
   configuration and press **Run**. The regular Debug and Release builds leave
   check executables off. Only this client checkout is needed: CMake fetches
   pinned SDK, UX and KDDockWidgets sources into the build's `_deps/` directory.
   The SDK and UX remain independent libraries; no sibling checkout, Python,
   Node.js or separate code-generation step is needed to build the program.

   If Qt Creator remembers an older kit or build cache, choose the current kit
   and a **new, short build directory**. Existing caches keep their compiler,
   library revision and local-source overrides; updating this checkout does not
   replace them. There is no need to delete the old build to start a fresh one.
4. Press **Connect**: on first launch the header has **Emulated device**
   selected, a device built into the program, so there is nothing else to start.
   For a real device, click the selector beside Connect, choose **TCP** and enter
   its host and port (pasting `host:port` fills both).
5. In the **Device tree**, right-click a Field and choose **Watch** (or a group and
   **Watch this group**); **Ctrl+K** finds an endpoint by name. **Start polling**,
   or **F5** to read once. These window actions first require a project and save
   their terminal Watch results there; Cancel sends no read. Pick a recorded
   Field in **Trend** to inspect its history.
   Double-click a writable value in the Watchlist to change it.
6. **Device → Emulated device settings…** changes the emulated device's inputs
   (Voltage, Current) while connected to it — watch the values follow.

**Disconnect** closes the connection; for the emulated device it also closes the
device.

## The window

- **Header:** the selector, which shows where the program connects
  ("Emulated device", "TCP · 192.168.1.10:5577") and opens a panel with
  **Recent** connections and **New connection**: the connection methods with each
  one's own settings; one **Connect** button, **Cancel** while connecting,
  **Disconnect** while connected; the connection state (an error says why, with
  **Retry**), a polling indicator with **Stop**, and the **Read-only** /
  **Changes allowed** switch: writes, Commands and Services stay off until you
  allow them. Nothing connects by itself: at start the last successful connection
  is only selected.
- **Docks in Measure:** Device tree and Files share the left stack; Trend and
  Viewer share the centre; Details is on the right. Watchlist, Problems,
  Transfers and Log share one bottom stack. Drag, tab, float or close them;
  **View** reopens them. Existing saved arrangements are retained; use
  **Reset perspective** to adopt these defaults.
- **Device tree and Details:** clicking an endpoint, pressing Enter or choosing
  **Show details** reveals its editor. Reopening the current endpoint preserves
  its input. Choosing another endpoint with changed or invalid input asks whether
  to discard it; Cancel keeps the input and selection, and nothing is applied
  automatically. Watch boxes and file tabs have independent selection. Compare
  keeps its own editor and confirmation while sharing the same connection.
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
  it. Unavailable commands stay visible with an explanation. Panel results open
  the existing panel; they do not close it when it is already open. Searching
  does not connect, read or execute anything. **Ctrl+K** still finds endpoints.
- **Watchlist:** like Live Expressions, with writing — one row per Field, values
  live while polling, a writable value changed in its own row. Only Fields are
  watched. The interval is one value for the list, in ms; 0 reads continuously at
  low priority, and writes always go first.
- **Trend:** saved Watch history, available offline. Choose a recorded Field,
  use the wheel or **+ / −** to zoom, drag to pan, or **Fit / Home** for the full
  range. Hover for the exact stored value and its status. **Follow latest**
  reads newly committed history; it does not send device requests. Panning or
  zooming pauses following. Gaps stay visible. See [Watch history](doc/HISTORY.md)
  for storage, precision and query limits.
- **Projects:** **File → New project…** chooses a folder; **Open project…** opens
  it again with its local documents, watched Field names, interval and layouts.
  Opening a project never connects, reads a device, starts polling or resumes a
  write. **Project settings…** changes its display name without moving the folder.
  `--project <folder>` and `--create-project <folder>` provide the same startup
  choices. See [Projects](doc/PROJECTS.md) for the format and ownership rules.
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
    device paths. It starts in the device's folder.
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
- **Status bar:** the connection, the Watchlist's last result, running transfers
  and the current error/warning counts. Click progress to open **Transfers**, or
  the counts to open **Problems**. **Log** keeps event history, with filtering,
  Copy, Save as and Clear; clearing history does not dismiss current problems.

The design and its next steps: [doc/WINDOW_DESIGN.md](doc/WINDOW_DESIGN.md).

## The project

One CMake project, in subdirectories:

| Directory | What it holds |
| --- | --- |
| `app/` | The program: its window and setup (`App`), `main.cpp`, the QML |
| `app/methods/` | The connection methods: the `ConnectionMethod` base class, the list `Methods.cpp`, and one directory per method (`tcp/`, `emulated/`) with its class and its QML |
| `demo-device/` | The emulated device: a library the program builds in, and `telemetry-demo-device`, a windowless copy used only by checks that need the device in another process |
| `tests/` | `telemetry-qt-client-checks`, which drives the real window, and the Python checks that start the windowless device |
| `cmake/` | The libraries (`TelemetryDeps.cmake`), the docking (`KDDockWidgets.cmake`) and the Windows build-path check (`BuildPathLength.cmake`) |
| `doc/` | The window design; the connection methods and how to add one |

### Editing the program in Qt Creator

The Projects view groups the application under **Application**, downloaded
libraries under **Dependencies**, and opt-in verification programs under
**Checks**. Expand **Application / Window / telemetry_qt_client_app** for its
**C++** and **QML** source groups, organized by Workspace, Project and files,
History and recording, Device, and Connection responsibilities. Styles keep
their own subtree. These are IDE groups, not extra libraries or generated copies.
`app/main.cpp` is the executable entry point;
`app/App.cpp` assembles the window, and `app/qml/Main.qml` defines its content.
These are the actual editable source files, not copies from a generated build.

After changing C++ or QML, **Build** (Ctrl+B), then **Run** (Ctrl+R). QML is
embedded as resources, so a source change needs a rebuild. To add a C++ file,
list it in `client_app_sources` in `app/CMakeLists.txt`; add a window QML file
to `client_ui_qml`. Connection methods have their own source/resource lists
in the same file. CMake then updates the IDE tree and the executable resources.
Library source changes should be made in their independent checkouts and
connected with the explicit overrides below.

Options:

- `TELEMETRY_CLIENT_EMULATED_DEVICE` (ON) — build the emulated device in. OFF
  leaves no device code in the program, and the device list has no entry for it.
- `TELEMETRY_CLIENT_BUILD_CHECKS` (OFF) — the checks and the windowless device;
  the `verify` preset enables them in a separate build.
- `TELEMETRY_SDK_GIT_TAG`, `TELEMETRY_UX_GIT_TAG` — the pinned library revisions
  fetched by default. Explicit cache values override those defaults.
- `FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK`, `FETCHCONTENT_SOURCE_DIR_TELEMETRYUX` —
  build against local checkouts instead (when changing a library too).
- `FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS` — a local KDDockWidgets source.

The tracked presets are `debug`, `release` and `verify`; none contains an
absolute Qt path or assumes SDK/UX folders beside this checkout. Dependency
sources live in `build/<preset-directory>/_deps/`, and their binary outputs in
the shorter `sdk/`, `ux/` and `kdd/` directories within the same build.

From a Windows PowerShell terminal, select the same Qt-provided tools as the
Creator kit. The paths below are **examples** for an installation in `C:/Qt`;
adjust them to your installation. Put this compiler before any MSYS2 compiler
on `PATH` so CMake does not mix toolchains:

```powershell
$qtRoot = 'C:/Qt/6.12.0/mingw_64'
$qtTools = 'C:/Qt/Tools'
$cmake = "$qtTools/CMake_64/bin/cmake.exe"
$env:PATH = "$qtRoot/bin;$qtTools/mingw1510_64/bin;$qtTools/Ninja;$env:PATH"
& $cmake --preset debug "-DCMAKE_PREFIX_PATH=$qtRoot" `
  "-DCMAKE_CXX_COMPILER=$qtTools/mingw1510_64/bin/g++.exe"
& $cmake --build --preset debug
& './build/qt612-debug/telemetry-qt-client.exe'
```

Use `release` instead of `debug` for an optimized build. On other platforms,
select the supported Qt 6.12 desktop toolchain and pass its prefix when Qt is
not already discoverable by CMake.

When changing either library, opt into its local checkout explicitly. For
example, after setting up the tools above, use a separate build so the normal
pinned build remains available. These paths are examples; no particular sibling
layout is required:

```powershell
& $cmake --preset debug -B build/local-debug `
  "-DCMAKE_PREFIX_PATH=$qtRoot" `
  '-DFETCHCONTENT_SOURCE_DIR_TELEMETRYSDK=C:/src/telemetry-sdk' `
  '-DFETCHCONTENT_SOURCE_DIR_TELEMETRYUX=C:/src/telemetry-ux'
& $cmake --build build/local-debug --target telemetry-qt-client
```

The library checkouts stay separate projects. Their uncommitted changes are
used only when that local-source override is set. Updated default pinned SHAs
do not replace values already in a cache, and a preset does not clear old
source overrides. Use a new short build directory when returning to the
documented defaults.

## Checks

The normal app build does not require Python or Qt Test. For checks, choose the
**Verification** (`verify`) preset, which enables the check executables and
requires Qt Test from the same kit. With the terminal tools above:

```powershell
& $cmake --preset verify "-DCMAKE_PREFIX_PATH=$qtRoot"
& $cmake --build --preset verify
& "$qtTools/CMake_64/bin/ctest.exe" --preset verify
```

CTest runs the CMake-registered subset, including the storage and native history
checks. The full suite also drives window, TCP and process-lifecycle journeys.
It requires **Python 3.11 or newer**, using only its standard library:

```powershell
python tests/run_all.py --build build/verify --output-dir C:/telemetry-check-results/new-run
```

The output directory must be new and outside the source workspace; the path
above is an example. These checks use disposable emulated devices and change
their state; do not direct them at physical hardware. Run from the same Qt tool
environment so the executables can find the matching Qt DLLs and SQLite plugin.

| Check | Run |
| --- | --- |
| Everything below, in one command | `python tests/run_all.py --build <build dir> --output-dir <dir>` |
| Every visible string in QML and JavaScript goes through `qsTr` | `python tests/check_strings.py` |
| No object of the build is deeper than the Windows build-path guard records (`cmake/BuildPathLength.cmake`) | `python tests/check_build_paths.py --build <build dir>` |
| First run: the emulated device on the start card, one click connects, its window from the Device menu, an input reaching the device, Disconnect closing it | `telemetry-qt-client-checks --demo-device-check` |
| The selector and its panel: nothing connects at start, every method's form opens, missing settings named, `host:port` pasted or typed, Recent keeps an entry this build cannot use and survives a restart | `telemetry-qt-client-checks --connection-check --port <port of telemetry-demo-device>` |
| Shared menu/toolbar Actions, keyboard shortcuts, disabled commands and every panel's registry entry | `telemetry-qt-client-checks --workspace-check` |
| Project folders, atomic metadata and exclusive writer; asynchronous import and cancellation | `telemetry-project-state-checks`, `telemetry-project-import-checks` |
| Exact recording, rollback, bounded storage, readonly ranges and historical presentation | `telemetry-recording-store-checks`, `telemetry-recording-history-checks`, `telemetry-history-view-checks` |
| Real TCP recording, accepted Stop/disconnect and visible storage refusal | `telemetry-watch-recording-checks` |
| Native Start/project choice, Cancel, preserved Fields, Stop/commit and Close/drain | `telemetry-qt-client-checks --recording-window-check` |
| New/Open, name settings, imported/local documents, restoration and path-safe file navigation | `telemetry-qt-client-checks --project-check` |
| Real TCP watch-name restoration, schema change, preserved drafts, missing documents and no automatic polling | `telemetry-qt-client-checks --project-presentation-check` |
| Missing and invalid descriptors: files remain readable, no endpoint requests, a real Disconnect, no QML warnings | `telemetry-qt-client-checks --files-only-check` |
| Independent perspectives, drafts and pending requests across switches, failed saves/restores, and the chosen view after a separate-process restart | `python tests/check_perspectives.py --client <telemetry-qt-client-checks> --output-dir <dir>` |
| Read, edit, write, Command and Service; a second TCP client refused; reconnect keeps the change | `telemetry-qt-client-checks --smoke-test --port <port of telemetry-demo-device>` |
| 65 watched Fields in portions, Stop, individual reads, reconnect | `python tests/check_watchlist.py --emulator <telemetry-demo-device> --client <telemetry-qt-client-checks> --output-dir <dir>` |
| Ordered Mixed Batch, and refusal on devices without it | `python tests/check_batch.py …` (same arguments) |
| The device process exits after a Command or Batch: OutcomeUnknown, recovery, no replay | `python tests/check_process_lifecycle.py …` (add `--batch`) |
| The device's TCP boundaries, both profiles | `python tests/check_tcp.py --emulator <telemetry-demo-device> --output-dir <dir> [--profile legacy]` |
| Configuration persistence of the device | `python tests/check_persistence.py --emulator <telemetry-demo-device> --output-dir <dir>` |
| The layout comes back after a restart; damaged or missing files fall back to the default; the title-bar float button | `--prepare-layout`, `--expect-layout restored\|default`, `--title-bar-check` with `--layout-file` |

## Adding a connection method

A method is one subclass of `ConnectionMethod` with its own settings form: a new
directory under `app/methods/`, one line in `app/methods/Methods.cpp`, its files
in `app/CMakeLists.txt`. The window, Recent and the other methods do not change.
What the base class assumes, the unusual links it was checked against, and the
SDK side (links and framings) are in
[doc/CONNECTION_METHODS.md](doc/CONNECTION_METHODS.md).

## Licence

This repository is MIT. The program links KDDockWidgets, which is GPL-2.0-only or
GPL-3.0-only, or commercial from KDAB: using the program inside your organisation
is not restricted; giving the built program to others means the GPL or a KDAB
licence (a summary, not legal advice).
