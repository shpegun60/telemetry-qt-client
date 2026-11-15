# Telemetry against the market: what is missing and what is awkward

Comparison of 11 November 2026. Two reviewers compared Telemetry with tools that do the
same jobs — one on **functionality** (what a user can get done), one on **windows and
workflows** (how many steps, where things are, which conventions users already know).
It extends an earlier, wider tool research with the closest relatives it lacked (the
parts of that research that still hold are in the [appendix](#appendix-from-the-first-tool-research)),
and its results are folded into the slices of the [roadmap](ROADMAP.md#slices).

**Evidence.** Facts about other tools come from their official documentation, cited
below; nobody installed or ran them. Where a site refused or timed out (the ST wiki for
CubeMonitor, the UaExpert documentation, the NXP community pages, the FreeMASTER user
guide PDF), the facts come from search excerpts and are marked *(excerpt)*. Statements
about Telemetry were checked in code or today's screenshots unless marked otherwise. The
weightings and rankings are the reviewers' judgement, not measurements with users.

## Main conclusions

1. **The protocol foundation is at the level of the closest relative.** NXP FreeMASTER
   is the nearest tool: its target-side variable description (TSA) plays the role of our
   Descriptor, its application commands the role of our Commands
   ([FreeMASTER user guide](https://mcuxpresso.nxp.com/mcuxsdk/latest/html/middleware/freemaster/doc/user_guide/user_guide.html)).
   Our first connection is already the shortest of the tools compared, because the device
   describes itself and no ELF or A2L file is needed.
2. **The gaps are in the work done around the values, not in the protocol.** Every tool
   compared can record to a file, save a whole workspace, and compare or restore
   parameter sets. Telemetry can do none of the three (verified: no recording, export or
   workspace code in the UX library, the client or the docking example).
3. **The largest visible gap is plotting several signals together.** J-Scope, Foxglove,
   PlotJuggler and MCUViewer all plot many series in one view; our Trend plots one Field.
4. **The team has already built parameter-set compare and restore — for Modbus.** The
   tooling of the team's own instruments, outside these repositories, dumps, restores and
   compares the calibration block and the settings. That is the strongest local evidence
   of what our users need from Telemetry.
5. **Our safest habit is worth keeping:** a change is staged, applied, then read back as
   a separate step. Editing a value straight in a grid, as FreeMASTER does, would be a
   step back. (Later the same day the owner chose writing a watched Field in its own
   row, as Live Expressions with writing; it keeps the habit: Enter writes, then the
   value is read back.)

## Functionality by user job

| Job | What the market offers (documented) | Telemetry today | Gap | Weight |
| --- | --- | --- | --- | --- |
| Connect and discover | FreeMASTER: the target describes its variables (TSA), no ELF; UART/USB/CAN/TCP ([FreeMASTER](https://www.nxp.com/design/design-center/software/development-software/freemaster-run-time-debugging-tool:FREEMASTER)). J-Scope keeps connection, ELF and symbols in a `.jscope` project ([J-Scope](https://kb.segger.com/J-Scope)) | Descriptor download over TCP, UART or WebSocket. Host and port typed each time | Saved and recent connections; "not a Telemetry server" instead of "Malformed frame" | Medium |
| Find a signal | MQTT Explorer search and filter ([MQTT Explorer](https://mqtt-explorer.com/)); Qt Creator locator on Ctrl+K from anywhere ([locator](https://doc.qt.io/qtcreator/creator-editor-locator.html)) | Search by name and path inside the tree panel (#45) | A global shortcut; paths without the protocol root | Low |
| Watch many values | J-Scope shows Min/Max/moving average per symbol ([J-Scope](https://kb.segger.com/J-Scope)); Modbus Poll has many windows, display formats and scaling ([Modbus Poll](https://www.modbustools.com/modbus_poll.html)); UaExpert lists value, status and timestamps per item | Scalars of 8 bytes or less, polling, ReadMany in portions of 32. No unit, no time, no column headers; the list is emptied on disconnect | Struct members; device time and validity; unit; min/max/mean; limit colouring; survives a disconnect | **High** — the first real device's Fields are structs with a snapshot |
| Plot | J-Scope: several channels, cursor value, trigger, zoom ([J-Scope](https://kb.segger.com/J-Scope)). Foxglove: many series, choice of time source, downsampling that keeps min/max, CSV from the plot ([Foxglove Plot](https://docs.foxglove.dev/docs/visualization/panels/plot)). PlotJuggler: drag series in ([PlotJuggler](https://github.com/facontidavide/PlotJuggler)). MCUViewer: cursors, statistics ([MCUViewer](https://github.com/klonyyy/MCUViewer)) | Trend: one Field, 512 points, host time, automatic scale, Clear only | Several series (Ua/Ub/Uc), pause, cursor readout, statistics over the window, fixed axes and time window, device time | **High** for series, pause and statistics; Low for triggers |
| Record, export, replay | J-Scope exports CSV ([J-Scope](https://kb.segger.com/J-Scope)); CubeMonitor logs CSV and replays records ([CSV log](https://wiki.st.com/stm32mcu/wiki/STM32CubeMonitor:How_to_log_data_in_a_.csv_file)) *(excerpt)*; Serial Studio records and replays CSV ([Serial Studio](https://serial-studio.com/)); Modbus Poll logs to text or Excel | **None** | CSV recording of the Watchlist with device time and validity; Trend export; copy a table. Replay by opening the CSV elsewhere | **High** — commissioning and calibration need a record |
| Write and calibrate parameters | CANape: calibrate online or in a file; compare calibration files ([CANape vCDM](https://www.vector.com/en/product/canape/option-vcdm/)). INCA: working and reference pages, list and compare datasets ([INCA](https://www.etas.com/en/products/inca-details.php)) | One Field at a time: draft, Apply, separate readback. Mixed Batch of up to 32 ordered steps that cannot be saved. "Compare endpoint" is a second selection, not a diff | Snapshot the writable Fields to a file; compare device against file; apply chosen differences with readback; "changed live, not committed" marker | **High** — the team rebuilt exactly this for Modbus |
| Commands | FreeMASTER application commands with result codes | Arguments, Service responses; Accepted, Executed and OutcomeUnknown kept apart | A confirmation step for chosen Commands; a button bound to a Command by name | Low — at parity |
| Dashboards | FreeMASTER HTML pages; Serial Studio builds a dashboard from the frame description ([getting started](https://github.com/Serial-Studio/Serial-Studio/blob/master/doc/help/Getting-Started.md)) | Own QML panels need C++; access by name is planned (S1-C) | A few bindable widgets (value, unit, validity; button to Command); an overview generated from the Descriptor and presentation metadata | Medium for programmers |
| Workspace file | J-Scope `.jscope`, MCUViewer `.mcuv`, Foxglove layout JSON ([layouts](https://docs.foxglove.dev/docs/visualization/layouts)), Modbus Poll "Save Workspace", FreeMASTER `.pmpx` *(excerpt)* | Dock geometry only, saved on exit | One workspace file: connection, watched paths, interval, trend series, layout | **High** — every tool compared has one |
| Alarms and limits | Grafana thresholds; UaExpert alarms *(excerpt)* | Advisory min/max/step in the editor only | Colour rows that are out of range, invalid or stale | Medium |
| Units and formats | Modbus Poll formats and scaling; Grafana units, value mappings, overrides | Labels, units and help per exact path in presentation metadata; not shown in Watchlist or Trend | Units everywhere; decimals per Field; one entry for repeated members (phases) | Medium |
| Automation | FreeMASTER JSON-RPC with Python and other clients; Serial Studio API; Modbus Poll automation | C++ clients; the JS Session runs over WebSocket only | A command-line tool (`list/read/write/call/watch --csv`, JSON output), then a Python package | **High** — every bench check here is Python |
| Link diagnostics | Modbus Poll traffic monitor | Per-item statuses; no counters or round-trip time in the UI | Request rate, round-trip time, timeouts, reconnects, last error in words | Medium |
| Access control | FreeMASTER password levels and read-only enforcement on the target (user guide) | A UI permission switch only; no authentication in the SDK | Device-side access levels before any device exposes writes | Medium, later |

## Windows and workflows

Step counts from documented walkthroughs; ours measured in today's screenshots.

| Workflow | The tools compared | Telemetry today |
| --- | --- | --- |
| First connection | J-Scope 7 steps, CANape 7, Serial Studio 5, INCA 23 | 4 actions to the first value (6 with another port); shortest, but the address is not remembered |
| Find a signal | Global locator (Qt Creator), filter with multi-select (Foxglove) | Search in the tree only; Tab skips the results |
| Watch many | Drag nodes from the tree onto the watch view (UaExpert, CANape); a grid with Name/Value/Type/Min/Max columns (J-Scope) | Tick boxes, Add, unfold the Watchlist, Start; rows without headers, value above its name |
| Plot several together | Drag series onto a plot; colour, scale and visibility per series; several plots | One Field per Trend, tabbed over the Watchlist so values and plot are never seen together |
| Change a parameter | Parameter window beside the plot (CANape); working and reference pages (INCA) | Allow, select, Edit, change, Apply + Refresh; the result is a line of text; no device-versus-new view, no Revert |
| Save and reopen | Ctrl+S / Ctrl+O project files with an unsaved marker | A `.tproj` project file inside its folder (PF-1): New, Open and Save project on Ctrl+Alt+N/O/S, saved on close; Recent projects, Save project as and Close project; no unsaved marker |
| Lost connection | Not described in the documents fetched; UaExpert shows a status per item | The Watchlist is emptied; 4 or more actions plus adding every Field again |
| Measure vs configure | Qt Creator mode bar (Ctrl+1…); CANape measurement and parameter windows side by side; a device web panel the team built lists measurements first | No distinction; the centre is an empty editor |

**Conventions we lack:** dragging a signal onto a watch or plot; a watch table with
column headers; right-click menus; a workspace file; a status bar; a global find; keyboard
shortcuts (Ctrl+S/O, Delete, Ctrl+C); per-series colour and scale; several plots; an
overview generated from the device description.

**Proposed layout (Qt), measurement first:**

```
+----------------------------------------------------------------------------------+
| File  View  Device  Help                                                         |
| [Measure] [Configure] [Developer]   * Connected - Emulator 127.0.0.1:5577 -      |
|   (Ctrl+1/2/3)                        Dynamic  Polling 8 - 500 ms [Stop]         |
|                                       Changes: off   [Find... Ctrl+K]            |
+--------------+---------------------------------------------+---------------------+
| Signals      | Watch                                       | Trend               |
| [Find...   ] | Name   Value    Unit  Age    Status   Plot  | Ua -- Ub -- Uc      |
| v Measure    | Ua     230.12   V     0.3 s  ok       [x]   | ~~~~~~~~~~~~~~~~    |
|  [x] Voltage | Ia       2.01   A     0.3 s  ok       [x]   | legend: live values |
|  [ ] Power   | P      460.0    W     2.1 s  stale    [ ]   | [+ New trend]       |
| > Config     +---------------------------------------------+---------------------+
| > Commands   | Details: selected signal - path, type, raw value, [Read now]      |
+--------------+-------------------------------------------------------------------+
| live | last reply 12 ms | 8/8 ok | errors 0 | workspace: bench.tlmws *           |
+----------------------------------------------------------------------------------+
```

- **Measure** — the layout above.
- **Configure** — the same tree filtered to Config, Commands and Services; in the centre a
  parameter table: Name, Device, New, Unit, State (pending, applied, read back,
  refused); *Apply selected* with readback, *Revert*, and *Commit* as a separate
  confirmed step; a change history below.
- **Developer** — Batch, Compare, the raw endpoint editor, a protocol log, the example
  panel. Protocol words (ReadMany, FieldRead, canonical zero) appear only here.
- **The web UI mirrors the meaning, not the panels:** a sidebar with the same groups in the
  same order as that device web panel (Measure, then Configure, then Device and
  Developer at the bottom), the status bar as a footer, the same words from one string
  table, the same workspace JSON.

## Ranked additions

Merged from both reviews, most valuable first; each is placed in the slice plan.

| # | Addition | Size | Slice |
| --- | --- | --- | --- |
| 1 | Measurement-first default layout; Trend beside the Watchlist, not tabbed; Batch, Compare and Example out of the default | S | S4-A |
| 2 | Struct members and device time and validity in the Watchlist and Trend | M | S3-A, S3-B |
| 3 | Watch as a real table: Name, Value, Unit, Age, Status; min/max/mean; limit colouring; sorting, multi-select, Delete, Ctrl+C | M | S4-H |
| 4 | Keep the work across a lost connection | M | S4-B |
| 5 | Workspace file: connection and recent connections, mode, watched paths, interval, trend series, layout; on load Fields are matched by path and checked against the fingerprint; nothing connects or polls by itself | M | S4-I |
| 6 | Record the Watchlist to CSV with device time, validity and status; export the Trend; copy a table | M | S3-D |
| 7 | Trend v2: several series, colour and visibility per series, legend with live values, pause, cursor readout, statistics over the window, fixed axes and time window | M–L | S3-E |
| 8 | Parameter sets: snapshot the writable Fields to a file, compare device against file, apply chosen differences with readback, "live, not committed" marker, Commit as a separate confirmed step | M+M | S6-A, S6-B |
| 9 | Measure / Configure / Developer views on Ctrl+1..3, with a Configure parameter table; protocol words only in Developer | M | S4-G, S6-C |
| 10 | Header and status bar: connection, polling with Stop, link status (rate, round-trip, timeouts, reconnects, last error in words) | S | S4-C |
| 11 | Direct manipulation: drag from tree or search onto Watch or Trend, right-click menus, Ctrl+K find, keyboard shortcuts | M | S4-J |
| 12 | Command-line tool `list/read/write/call/watch --csv` with JSON output, then a Python package | M, then L | S7-A |
| 13 | Presentation metadata v2: decimals per Field, one entry for repeated members, a "confirm" flag for Commands | S | S4-D |

## What not to copy

- **No-code dashboard or flow editors** (CubeMonitor's flow editor, FreeMASTER's HTML
  builder, Serial Studio's project editor) — a large surface for a library meant to be
  simple; programmers have QML.
- **Reading memory by address through a debug probe** (J-Scope, MCUViewer, CubeMonitor) —
  it bypasses the device's validation; described Fields are the safer contract.
- **A host-side microsecond oscilloscope, triggers or recorder** — polling cannot deliver
  them; if waveforms are needed, the device should return a captured block from a
  Service, and Trend should say it shows polled readings.
- **A historian, MDF4, session databases or cloud layouts with seats** — CSV and the
  workspace JSON are enough for a bench.
- **An alarm engine with notifications and acknowledgement** — the protocol has no event
  stream; colouring rows is enough.
- **A scripting language inside the GUI** (CANape CASL, PlotJuggler Lua) — offer the
  command-line tool and Python outside it.
- **Host-side conversion formulas** — the device already publishes physical units; a
  second conversion could disagree with it.
- **Writing as soon as a cell is edited** — stage, apply and read back instead.
- **A general undo for device writes** — a write cannot be undone in general; offer Revert
  to the last value read and a change history.
- **INCA's database, project, workspace and experiment chain; Qt Creator's eight modes;
  dataset merging for teams** — too heavy for this job; three views are enough.

## Tasks to add to the user test

The user test in the [roadmap](ROADMAP.md#how-to-measure-simpler)
should also ask participants to record 8 values for one minute to CSV, and to compare
the device with a saved parameter set and restore one value.

## Appendix: from the first tool research

An earlier research of the same day compared a wider set of tools. Its account of
Telemetry's state at the time is out of date (search, adding several Fields and Trend
have been built since), so only the parts that still hold are kept here, translated.
It, too, rests on the tools' documentation: nothing was installed or run, and there
were no user trials, speed tests or memory measurements.

### What the sources show, and what not to assume

| Tool and source | What the source describes | What to take for Telemetry | What not to assume |
| --- | --- | --- | --- |
| [UaExpert: Data Access View](https://documentation.unified-automation.com/uaexpert/2.0.2/html/data_access_view.html) | Variables picked from a tree; a list with path, type, value, status and timestamps; chosen columns, units and precision | A clear full path, several Fields added at once, a status per Field, time and units shown when known | OPC UA subscriptions are not our polling; the time a reply arrives is not the time of the measurement |
| [MQTT Explorer](https://mqtt-explorer.com/) | A topic hierarchy, search and filter, current and previous values, plots | Search in the tree, the full path as context, a predictable place for the data | Our endpoints do not become MQTT topics; a plot does not appear without a data source and storage |
| [Qt Creator: detach views](https://doc.qt.io/qtcreator/creator-how-to-detach-views.html) | Views detached and returned, closed views reopened, the initial layout restored | Tabs, floating, moving, a panels menu, Reset, the connection state always reachable | Its documentation does not show that our layout passed manual dragging or several monitors |
| [STM32CubeMonitor](https://wiki.st.com/stm32mcu/wiki/STM32CubeMonitor%3ASTM32CubeMonitor_overview) | Monitoring STM32 variables while running, a browser dashboard, separate nodes for probe, variables and processing | Keep connection, choice of data and presentation apart; simple Start/Stop and a visible data source | Probe access to STM32 variables is not available through Telemetry; do not claim equal rates or abilities |
| [Foxglove: layouts](https://docs.foxglove.dev/docs/visualization/layouts), [plot](https://docs.foxglove.dev/docs/visualization/panels/plot) | Panels, tabs, saved and exported layouts; plots with a choice of time source and thinning of dense points | Workspace presets; for plots, the time source stated, bounds on memory and points | Local arrival time is not device time; Telemetry has no replay, stream or historian because of this |
| [Ignition Perspective](https://www.docs.inductiveautomation.com/docs/8.3/ignition-modules/perspective/views-in-perspective) | Embeddable views, Design and Preview modes, access rules enforced on the server | Reusable components, a clear line between viewing and editing, authorisation on the device or server | A disabled button is not authorisation; a full SCADA or designer only for a real need |
| [Grafana](https://grafana.com/docs/grafana/latest/visualizations/dashboards/build-dashboards/create-dashboard/), [value mappings](https://grafana.com/docs/grafana/latest/visualizations/panels-visualizations/configure-value-mappings/) | Data source, query and visualisation kept apart; layouts, saved dashboards, value mappings | Data source and widgets apart; labels, units and conditional states where their meaning is known | A plot or dashboard creates no history store, and proves no SCADA scale |
| [FlowFuse Node-RED Dashboard 2.0](https://dashboard.flowfuse.com/getting-started), [chart](https://dashboard.flowfuse.com/nodes/widgets/ui-chart.html) | Dashboard → page → group → widget; a chart bounded by time or point count | A small set of independent components; a bounded history for a local plot | No need to embed Node-RED or a flow runtime in the SDK |
| [PicoScope 7](https://www.picotech.com/products/picoscope-7-software) | A configurable workspace, several displays, most of the area given to the graph | Keep the main measurements first, let tools hide, check small screens | High-speed capture, triggers and hardware bandwidth do not follow from a GUI |

### What a correct plot needs

- **The origin of every point:** the value, its Field id and path, its unit, its status,
  the session and schema generation, and its time. When only the client's arrival
  time exists, show it as *time received*, never as the moment the device sampled.
- **No joining across a break:** after a partial ReadMany, a timeout, a disconnect or a
  schema or session change, old and new data are not joined as one measurement. Show the
  gap, or a documented interpolation.
- **No implied synchronisation:** Fields read one after another are not a synchronous
  snapshot. Where phases or a power calculation need consistency, the device has to
  supply it, for example as one application-defined snapshot with its time or epoch.
- **Stated limits:** fix the number of series and points, the memory and the redraw
  rate, and measure them with gaps and under load. Keep the precision of `U64`/`S64`:
  keep the original for labels and export, and define the axis scaling and its
  tolerated error.
- **Measurement:** measure the full cycle time, the p50/p95/p99 latency, the actual
  interval, skipped ticks and errors, transport bytes, CPU and RAM, at fixed sets of 8,
  16, 32 and 65 Fields. Results on localhost are not results on a microcontroller or a
  real UART.

### What calibration and persistence need

1. **Each calibration point** records the channel, the unit, the reference and its
   identity, the device mode, the settling conditions, the actual values, and the
   uncertainty where it is defined. Traceability and uncertainty do not follow from
   having a reference alone
   ([NIST](https://www.nist.gov/metrology/metrological-traceability)).
2. **Kept apart:** recording the points, computing candidate coefficients, reviewing
   them, applying them on the device, and the confirming readback. The method and the
   device define the structure, the formula and the limits; a wizard does not.
3. **Durable commit confirmed on its own:** the application-defined commit, a restart, a
   second read, and the diagnosis of a failed save. *Accepted*, *executed* and *outcome
   unknown* are not interchangeable, and an unknown outcome is never retried by itself.
4. **The result record and its export** keep the procedure version, the identity of the
   device and the reference, the raw points, the units, the candidate and confirmed
   coefficients, and the actual result. This is a requirement on a future application,
   not a claim of metrological certification.
5. **Physical qualification is separate:** who owns the memory, consistency across a
   reset or power loss, flash endurance, the safety of writing coefficients, and an
   independent check on the real measurement path.
