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

1. In Qt Creator, **Open Project** → this folder's `CMakeLists.txt`, choose a Qt
   6.12 LTS desktop kit with **Qt Graphs**, **Qt Quick 3D**, **Qt Shader Tools**
   and **Qt Quick Timeline**, **Run**. Qt SQL with its SQLite driver is also
   required. The first configuration downloads the two libraries
   and [KDDockWidgets](https://github.com/KDAB/KDDockWidgets) (network access once).

   On Windows the build directory must be short: the build writes files about
   140 characters below it, and the compiler cannot open a path longer than 259
   characters. Qt Creator's default (`build/Desktop_Qt_…_Debug` under a deep
   folder) can exceed that; configuration then stops and says so. Use
   `build/Debug` (**Projects → Build → Build directory**), or for every project
   **Preferences → Build & Run → Default Build Properties → Default build
   directory** = `./build/%{BuildConfig:Name}`. A build directory made before
   the libraries moved to `sdk/`, `ux/` and `kdd/` builds them once more there;
   the old `_deps/*-build` folders can be deleted.
2. Press **Connect**: on first launch the header has **Emulated device**
   selected, a device built into the program, so there is nothing else to start.
   For a real device, click the selector beside Connect, choose **TCP** and enter
   its host and port (pasting `host:port` fills both).
3. In the **Device tree**, right-click a Field and choose **Watch** (or a group and
   **Watch this group**); **Ctrl+K** finds an endpoint by name. **Start polling**,
   or **F5** to read once. These window actions first require a project and save
   their terminal Watch results there; Cancel sends no read. Pick a recorded
   Field in **Trend** to inspect its history.
   Double-click a writable value in the Watchlist to change it.
4. **Device → Emulated device settings…** changes the emulated device's inputs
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

Options:

- `TELEMETRY_CLIENT_EMULATED_DEVICE` (ON) — build the emulated device in. OFF
  leaves no device code in the program, and the device list has no entry for it.
- `TELEMETRY_CLIENT_BUILD_CHECKS` (ON) — the checks and the windowless device.
- `TELEMETRY_SDK_GIT_TAG`, `TELEMETRY_UX_GIT_TAG` — the library revisions fetched.
- `FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK`, `FETCHCONTENT_SOURCE_DIR_TELEMETRYUX` —
  build against local checkouts instead (when changing a library too).
- `FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS` — a local KDDockWidgets source.

From a terminal:

```powershell
cmake -S . -B ../telemetry-qt-client-build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build ../telemetry-qt-client-build
```

When changing the libraries alongside this program, point the same project at
both sibling checkouts. Without these options, CMake fetches the published
revisions, which do not include uncommitted local library changes:

```powershell
$telemetryWorkspace = (Resolve-Path ..).Path
cmake -S . -B ../.build/client-612 -G Ninja `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64 `
  "-DFETCHCONTENT_SOURCE_DIR_TELEMETRYSDK=$telemetryWorkspace/telemetry-sdk" `
  "-DFETCHCONTENT_SOURCE_DIR_TELEMETRYUX=$telemetryWorkspace/telemetry-ux"
cmake --build ../.build/client-612
```

## Checks

They change device state: run them only against the emulated device. Output goes
to a directory outside this folder.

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
