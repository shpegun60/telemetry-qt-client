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
   6.4+ desktop kit, **Run**. The first configuration downloads the two libraries
   and [KDDockWidgets](https://github.com/KDAB/KDDockWidgets) (network access once).
2. In the header, pick **Emulated device** and press **Connect**. The emulated
   device is built into the program: nothing else to start. To use a real device,
   type its `host:port` instead.
3. In the **Device tree**, right-click a Field and choose **Watch** (or a group and
   **Watch this group**); **Ctrl+K** finds an endpoint by name. **Start polling**,
   or **F5** to read once. Pick a watched Field in **Trend** to plot it.
   Double-click a writable value in the Watchlist to change it.
4. **Device → Emulated device settings…** changes the emulated device's inputs
   (Voltage, Current) while connected to it — watch the values follow.

**Disconnect** closes the connection; for the emulated device it also closes the
device.

## The window

- **Header:** the device (the emulated device, recent addresses, or a typed
  `host:port`), one **Connect**/**Disconnect** button, the connection state (an
  error says why, with **Retry**), a polling indicator with **Stop**, and the
  **Read-only** / **Changes allowed** switch: writes, Commands and Services stay off
  until you allow them.
- **Docks:** Device tree on the left; the Watchlist in the centre; Trend and the
  Details of the selected endpoint on the right. Drag, tab, float or close them;
  **View** reopens them; **View → Reset layout** returns to the default. The layout
  is saved when the window closes.
- **Watchlist:** like Live Expressions, with writing — one row per Field, values
  live while polling, a writable value changed in its own row. Only Fields are
  watched. The interval is one value for the list, in ms; 0 reads continuously at
  low priority, and writes always go first.
- **Status bar:** the connection, the Watchlist's last result and an error count;
  clicking the count opens the **Log**.

The design and its next steps: [doc/WINDOW_DESIGN.md](doc/WINDOW_DESIGN.md).

## The project

One CMake project, in subdirectories:

| Directory | What it holds |
| --- | --- |
| `app/` | The program: its window and setup (`App`), `main.cpp`, the QML |
| `demo-device/` | The emulated device: a library the program builds in, and `telemetry-demo-device`, a windowless copy used only by checks that need the device in another process |
| `tests/` | `telemetry-qt-client-checks`, which drives the real window, and the Python checks that start the windowless device |
| `cmake/` | The libraries (`TelemetryDeps.cmake`) and the docking (`KDDockWidgets.cmake`) |
| `doc/` | The window design |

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
cmake -S . -B ../telemetry-qt-client-build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.10.1/mingw_64
cmake --build ../telemetry-qt-client-build
```

## Checks

They change device state: run them only against the emulated device. Output goes
to a directory outside this folder.

| Check | Run |
| --- | --- |
| First run: pick the emulated device, Connect, its settings window, an input reaching the device, Disconnect closing it | `telemetry-qt-client-checks --demo-device-check` |
| Read, edit, write, Command and Service; a second TCP client refused; reconnect keeps the change | `telemetry-qt-client-checks --smoke-test --port <port of telemetry-demo-device>` |
| 65 watched Fields in portions, Stop, individual reads, reconnect | `python tests/check_watchlist.py --emulator <telemetry-demo-device> --client <telemetry-qt-client-checks> --output-dir <dir>` |
| Ordered Mixed Batch, and refusal on devices without it | `python tests/check_batch.py …` (same arguments) |
| The device process exits after a Command or Batch: OutcomeUnknown, recovery, no replay | `python tests/check_process_lifecycle.py …` (add `--batch`) |
| The device's TCP boundaries, both profiles | `python tests/check_tcp.py --emulator <telemetry-demo-device> --output-dir <dir> [--profile legacy]` |
| Configuration persistence of the device | `python tests/check_persistence.py --emulator <telemetry-demo-device> --output-dir <dir>` |
| The layout comes back after a restart; damaged or missing files fall back to the default; the title-bar float button | `--prepare-layout`, `--expect-layout restored\|default`, `--title-bar-check` with `--layout-file` |

## Licence

This repository is MIT. The program links KDDockWidgets, which is GPL-2.0-only or
GPL-3.0-only, or commercial from KDAB: using the program inside your organisation
is not restricted; giving the built program to others means the GPL or a KDAB
licence (a summary, not legal advice).
