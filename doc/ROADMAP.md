# Roadmap

Where Telemetry goes next, across its three repositories, and in which order.
Planned on 11 November 2026 from a review of the libraries, the program and other
tools, and corrected by the owner's decisions of the same day. A status here is as of
the document's last edit. Completed slices are recorded by their commits and
maintained checks; links to earlier pull requests remain as history.

The repositories:

- [telemetry-sdk](https://github.com/shpegun60/telemetry-sdk): everything that is not
  GUI. The protocol, the device model, the codec, the C++ and JS clients, the
  transports, the device-side server and the generator.
- [telemetry-ux](https://github.com/shpegun60/telemetry-ux): the GUI library. The Qt
  Quick panels, the web Configurator, the providers and bindings, and starters.
- **telemetry-qt-client** (this repository): the ready Qt program. It is built on the
  two libraries, has the emulated device built in, and is the model for writing one's
  own program.

Related documents: the [client symmetry decision](CLIENT_SYMMETRY.md), the
[architecture review of the split](ARCHITECTURE_REVIEW.md), the
[market comparison](MARKET_COMPARISON.md), the [window design](WINDOW_DESIGN.md) and
the [connection methods](CONNECTION_METHODS.md).

## Current checkpoint — 14 November 2026

**The whole roadmap is not complete.** P-1's explicit project workspace is
implemented, followed by coordinated endpoint selection and the more compact
default dock arrangements (`78968bf`). Project-owned recording storage is in
`f9b7ac9`; the first integrated window recording/history slice added Start/Stop,
draining and commit acknowledgement, offline history selection, and the Qt Graphs
Trend with zoom, pan, exact cursor lookup and Follow latest. Its original
[acceptance receipt](evidence/history-2026-11-13/acceptance.json) remains unchanged.

The multi-series slice (`b8be007`) now supports up to 16 historical curves, saved
colors/visibility/focus and per-curve `y = k*x + b` display settings. These settings
reproject the bounded local numeric cache; they do not change stored raw values
or send device requests. The full Windows runner passed 42/42 groups, including
74 native SQL/QML multi-history checks with no Qt warnings. The two-file wording
followup (`1bcb9fe`) separately passed 1247 HistoryView checks on Windows and
Linux ASan/UBSan with leak detection. The full 42-group run was not repeated for
that followup. Debug and Release builds also passed. These are local results,
separate from remote CI and hardware; see the new
[acceptance and source mapping](evidence/history-multi-2026-11-14/README.md).

The categorical/history and tree-table follow-up is complete for its bounded
software scope. New recordings freeze bounded enum
dictionaries by recorded run/session/Field, while older recordings remain
readable without invented names. Boolean and safely plottable enum histories
use step/hold geometry and the bounded ordered categorical query reports partial
results when it reaches its cap. Raw stored values are unchanged.

The final dedicated Reader/View checks passed **1,027 RecordingHistory** and
**1,325 HistoryView** assertions on Windows Qt 6.12/MinGW 15.1 and on Linux
Qt 6.4.2 Core/Sql with GCC 13.3 ASan/UBSan and leak detection. The same 13 input
hashes matched; the Linux result does not qualify Qt Quick/Graphs. The scoped
receipts are `history-budget-02-acceptance.json` and
`history-linux-asan-02/acceptance.json`.

The actual-client TelemetryDark Device-tree/Details journey originally passed
**340 checks with zero warnings and 22 captures**
(`client-details-16/summary.json`): schema without reads, Current before/after
one explicit Read, native Request/Response keyboard navigation, one Service
call and local Boolean editing without Command execution. Its 269 source
hashes remained unchanged. The final empty-state follow-up passed **361 checks
with zero warnings**, including metadata before Read and native Service and
Boolean editing. The full native client runner now passed **43/43 groups** with
identical source inventories before and after. Normal Debug and verification
builds use the existing `third-party` pins (SDK `8af1f45`, UX `859ba44`) without
sibling-source overrides. The installed UX foundation passed 15/15 commands;
the final strict UX source compatibility run passed all nine commands.

Computer Use also verified the ordinary Debug application with a fresh default
layout: all four tree columns were visible without resizing, and Current showed
its definition before Read, then `2` and Refresh afterward. New/reset dock widths
are improved; saved dock layouts retain the user's arrangement. Tree column
widths and the Preview toggle are not yet persisted. See the completed
[Device-tree/Details plan](DeviceTreeDetailsDesign.md) for the actual-window
review and local receipts. These are local software results, not new remote CI
or hardware qualification.

The maintained checks under `tests/` cover project ownership and restoration,
endpoint activation, recording storage, readonly historical queries, history
presentation and the native recording window. They are separate evidence from
remote CI and physical-device qualification. [Projects](PROJECTS.md),
[Watch history](HISTORY.md) and [Recording storage](RECORDING_STORAGE.md) describe
the current implemented contracts; the detailed roadmap rows and dated design
sections below retain the broader scope and original proposals.

The architect, designer and consumer read all 266 tracked Markdown files in the
three repositories at the audit's input revisions. This was a documentation and
targeted source audit, not a new line-by-line qualification of every source file.
Historical receipts retain their original source identities. An old proposal's
"future" label is not evidence that the function is still missing today.

| Area | Implemented foundation | Still to implement |
| --- | --- | --- |
| Host workspace | Shared Actions/Views, command palette, saved perspectives, typed Problems/Log, guarded Device-tree/Details selection with independent Compare, compact defaults for new/reset layouts | Public UX command/view contexts; layout A's per-document docks and editor area; QML module/cache compilation |
| Measurement | Scalar Watchlist, sequential portions above 32 Fields, Dynamic row writes while polling; typed Boolean/enum drafts and bounded live step curves; project recording and up to 16 historical curves with frozen enum labels, exact cursor/Follow, independent colors and explicit display transforms | Full resizable measurement table, struct-member rows, lanes/separate axes, device time/validity, statistics, export and Grafana integration |
| Project state | New/Open, project-owned working files, name settings, local file explorer, asynchronous import, saved watch names/interval/open files/layouts; exact recording database and saved history basket/colors/transforms/visibility/focus | Saved history viewport and retention policy; connection credentials remain outside project metadata |
| Device files | List/Stat/Read/Write/Save through the session queue, transfers, format viewers, editing, files-only connections | Worker-thread parsing of large files, staged preparation/progressive table publication, the remaining files-only guidance and focus flows |
| Simple application integration | SDK Qt and JS Sessions, ReadMany/Batch, shared UX providers and existing starters | QML-owned `TelemetrySession`, access by path, ready shared host server, the complete 15-minute starter |
| Connection methods | TCP and emulated-device methods; SDK Link/Framer/LinkTransport split | Generic owned-transport Session entry point, serial method/decomposition, typed connection errors, additional framings, explicit recovery abandonment |
| SDK client symmetry | Static and Dynamic operations, one FIFO, owned host session/schema, generated ARM roots in existing tests | A1–A8 convenience/failure-contract work; portable discovery; broader generated-client qualification in the named Cortex-M7 job |
| GUI scope | Dynamic client is used by this program | B1–B5 removal of the still-shipped Static GUI providers/generators; Static C++/JS/TS clients remain in the SDK |

The smaller current-guide discrepancies found by this audit are being corrected
with the relevant implementation slice. Neither these corrections nor green CI
close the missing features. The detailed rows below distinguish a complete slice
from an implemented first part; dated design sections remain the design record.

V-1 is implemented in SDK `306f54e`; exact raw runtime endpoint lookup is in
`4e1b368`. P-1's project boundary now owns recording and the first historical
Trend implementation; SQLite and Qt Graphs remain client dependencies rather
than portable SDK/UX requirements. This is a first part of R-1/S3-E, not their
whole scope: device timestamps, separate lanes/axes, statistics, CSV/history
export, Grafana and automatic retention are not implemented. Normal reopening
does not reconnect, resume Watch or replay a mutation. Layout A's editor area
also remains a separate slice.

## Next execution order (owner, 13 November 2026)

Items 1–3 below are implemented in the Qt Creator setup slice, completed on
14 November. A fresh Debug configuration in Qt Creator 20.0.2 used the standard
**Desktop Qt 6.12.0** kit, MinGW 15.1 and Ninja. It built and ran the client,
connected its emulated device and read Voltage = 230. The custom Telemetry kit
was removed. Qt's installer registration on this machine selected MinGW 13.1
for its 15.1-built Qt package; the existing standard kit was repaired with
Qt's official sdktool, preserving its identity and other kits. The optional
[repair instructions](../cmake/QtCreator.md) explain this installation issue.

SDK, UX and KDDockWidgets sources now live in pinned `third-party/` submodules,
outside build directories. No sibling-source override was used. The project
proposes short build paths through `CMakeLists.txt.shared`; it does not create
kits or set machine-specific tools. Application, dependency and generated
groups are visible in Creator. Regular builds exclude checks; use
`TELEMETRY_CLIENT_BUILD_CHECKS=ON` in a separate verification build.

The local standalone Release run passed 40/40 groups, including the strengthened
38-check native palette test; CTest passed 10/10. The newly added dependency
preparation group passed its seven contracts separately. The combined runner
now contains 41 groups; a complete 41-group run is not claimed for this slice.
These are local results, not client CI or hardware qualification.

The setup-only 40/40 and separate dependency results above are historical. The
later multi-series slice passed the full expanded 42-group runner as recorded
at the current checkpoint.

An earlier Creator session became unresponsive during repeated UI automation;
its cause is unconfirmed. The clean standard-kit Build/Run above remained
responsive. No accessibility or code model feature was disabled. Item 4 is now
implemented within its stated overlay scope; item 5 is implemented in UX
`5003c7c` within the bounds below. A repeat
Creator check after the multi-series slice was stopped by physical Escape in
Computer Use, so that repeat UI journey is not claimed as passed. The normal
Debug build itself passed.

1. **Make the Qt Creator journey reproducible.** Open the root CMake project with
   the Qt 6.12 desktop kit, configure a short Debug build, build and run the real
   client, connect its emulated device and read values. Check incremental rebuilds
   and navigation to application C++ and QML. Keep the app's Run target clear;
   verification executables belong to a separate opt-in configuration. Record
   actual kit/compiler/module failures rather than treating a prior terminal
   build as proof of this journey.
2. **Tidy the CMake project view.** Group application, library dependencies,
   checks and generated targets without moving or duplicating source files.
   Verify the resulting tree in Qt Creator, including QML resource files. This
   is project organization, not a QML-module migration or a global IDE preference.
3. **Keep SDK and UX independent.** Following the owner's request for stable,
   editable `third-party/` sources, a client-only checkout initializes the
   qualified Git submodules there. Build cleanup must never remove library
   sources or edits. Explicit local-source overrides remain available for joint
   development. Existing checkouts are preserved; mismatched revisions require
   an explicit user update, and no sibling directory is implicitly selected.
4. **Resume the multi-series historical Trend.** Preserve the existing exact
   stored values, gaps, project ownership and offline behavior. Add bounded
   simultaneous curves, stable colors, visibility controls and exact per-series
   cursor readouts; keep a shared time axis and state the Y-scale behavior.
   **14 November implementation:** up to 16 curves share one recorded run/session,
   monotonic time origin and linear Y axis. Colors, visibility, focus and finite
   `k*x+b` display settings are saved by identity; earlier single-series and v2
   state remain readable. One bounded SQL worker stages each full update.
   Separate lanes/axes, saved viewport, statistics and export remain outside
   this slice. The earlier eight-lane sketch below is retained as a proposal,
   not a description of the implemented overlay.
5. **Add lazy Device-tree previews.** Show type information immediately from the
   descriptor. Poll only demanded visible/expanded Fields slowly, with a global
   request budget through the existing session FIFO; foreground work and Watch
   keep priority. Copy a structure once and expand its members locally. Search,
   model data access, Commands and Services must never execute device operations.
   Cache entries carry session/schema identity, age and stale status; collapse,
   hiding and disconnect stop future demand while accepted work drains normally.
   **14 November implementation:** one shared preview service per Session,
   at most one pending read and 500 ms global attempt spacing, with a 5-second
   refresh age. Cache payload is limited to 64 Fields/256 KiB, at most 8 KiB per
   Field; this is not the component's total RAM. Local type expansion adds at
   most 4,096 descendants in bounded pages. Details shows schema definitions
   before Read, offers bool/enum name-and-code choices and separates exact input
   from prepared F32/F64 text. Service request/response geometry and outcome
   filtering were corrected. The complete installed UX runner passed locally
   with 1,020 cache, 897 model and 478 native UI checks plus the existing suites;
   the architect, consumer and designer reviewed this scope and seven captures.
   Static provider parity, categorical graph rendering and hardware tests are
   not claimed by that original preview slice. The current tree-table follow-up
   uses four columns (Name, Value, Type, Access), keeps age/ordinary TTL staleness
   out of the tree presentation, and reuses the cache's existing guarded demand.
   Details shows Read before the first value, hides Edit for a known read-only
   Field and supports keyboard navigation of definitions and owned values.
6. **Categorical Watch and Trend presentation.** Reuse the typed bool/enum
   editor metadata for Watch row writes. Add step/hold rendering for Boolean
   and safely plottable enum values, retaining gaps and exact raw cursor values.
   Historical enum names require metadata frozen for the recorded schema and
   session; never borrow the currently connected device's names for old records.
   **14 November local implementation:** Dynamic Watch editors share exact
   Boolean/enum metadata; live curves retain at most 512 observations and at
   most 1,023 step vertices. Historical curves use recorded version-2 enum
   dictionaries, preserve version-1 reading, and select categorical cursor
   values at or before the requested time. Bounded categorical queries retain
   ordered observations instead of the numeric extrema envelope and explicitly
   report a partial range. This does not rewrite raw SQLite values or infer
   transitions between observations. The final 43-group client run and ordinary
   Debug launch passed with the pinned libraries. Grafana remains deferred.

The architect, designer and consumer review these slices. Each has its own
acceptance evidence; this list does not mark unfinished work as implemented.

## Decisions taken (owner, 11 November 2026)

- **Libraries and a program.** The two libraries stay libraries. A third repository
  holds the ready program, in Qt Quick and C++, so "start here" means opening one
  project in Qt Creator and pressing Run.
- **Docking: KDDockWidgets.** It is the existing, checked example, and the owner chose
  convenience over writing a docking of our own. The README carries the GPL/commercial
  note.
- **The GUIs use only the Dynamic client.** The Static provider leaves QML and the
  web.
- **The SDK keeps both clients symmetric in essence:** the same operations, statuses and
  outcomes, each in its own API style. Static is for a microcontroller and for any typed
  C++ program, a PC included. Work is judged on completeness, Dynamic convenience and
  Static convenience. Details: [CLIENT_SYMMETRY.md](CLIENT_SYMMETRY.md).
- **The emulated device is one entry of the device list.** Connect starts it, and
  Disconnect closes it. It has no buttons of its own. Its settings window is offered
  while connected with it.
- **A connection method is a subclass of one base class**, with its own settings form.
  Methods may be specific to a device. Details:
  [CONNECTION_METHODS.md](CONNECTION_METHODS.md).
- **No web client repository for now.** No real device speaks the browser's WebSocket
  profile yet. Web applications stay as examples in telemetry-ux.
- **Versions:** each library accepts any patch of the same minor version.
- **A Device files window** (asked for on 11 November 2026): an optional dock that lists the
  device's files, downloads them and opens them for analysis. Hidden by default,
  opened from the View menu, floating or docked like any panel. A device lists only
  the files it registers - today `descriptor.bin`, `session.bin` and
  `read-many.bin` - so logs or configurations appear once the firmware adds them.
  - The files are shown as a tree. The filesystem is flat, but the names carry
    paths, so the folders are virtual, built from the path segments.
  - Download one file, the selected ones or all, with progress and cancel.
  - System files are standardised and open in their own viewers: values, settings
    and logs as plain tables. Any other file opens in a text editor, binary in hex.
  - A codec reads one or more file formats. While Telemetry is in development a
    file's format follows from its path, by a convention that an SDK document,
    "Device file conventions", writes down for the firmware developer: which files to
    create, what goes in them, what they are called. Tables are proposed as CSV
    with a header row. A file with no codec opens as text or hex.
  - How the Descriptor is shown as a file is still to be designed with the designer.
  - The program always connects. A device without a descriptor, or with a rejected
    one, connects as "files only": telemetry is unavailable and says why, the files
    stay navigable, and a likely typo in the descriptor's name is pointed out. A
    device that does not speak the protocol is an error with no files.
  Slices F-1 to F-4; the design is in [DEVICE_FILES.md](DEVICE_FILES.md).

## Stages

Order: close what is open, then make the libraries simpler to use (that removes code
rather than adding it), then the measurement-first interface, then less maintenance.
Each stage is a few small, tested changes. The owner's current workflow is to
review with the architect, designer and consumer, run the relevant local checks,
then commit and push to `main` directly. Remote CI continues in the background.

1. **Finish what is open.** Merge the Watchlist table, the tree actions, writing while
   polling and writing from a row. Remove the Static provider from the GUIs.
2. **One simple entry point.**
   - A QML `TelemetrySession` that owns the session and binding, so that panels take
     `session:` and need no C++.
   - One CMake target.
   - A host TCP device server in the SDK.
   - Access by name for one's own widgets.
   - One page, "your device in a Qt panel in 15 minutes", whose snippets compile in
     CI.

   What it should look like for the user:

   ```qml
   TelemetrySession { id: dev; host: "127.0.0.1"; port: 5577 }
   EndpointTreePanel { session: dev }
   WatchlistPanel  { session: dev; fields: ["measure.*"] }
   TrendPanel      { session: dev; field: "measure.Voltage" }
   ```

3. **A real device's data.**
   - Struct members watched as rows from one read.
   - Time and validity taken from a device-supplied snapshot, with host time only when
     the device supplies none, and labelled as such. The emulated device gains such a
     snapshot so this is tested without hardware.
4. **A measurement-first interface.**
   - The Watchlist survives a lost connection: values go stale with their age, Fields
     are matched again by path, and polling resumes.
   - Units and time come from presentation metadata.
   - Plain wording from one string table for QML and the web.
   - Protocol terms appear only in a developer view.
5. **Less maintenance.** Stop committing evidence bundles, and move useful review probes
   into regression tests.

## Order from here (owner and agents, 15 November 2026)

The owner's decisions of 15 November 2026:
- Recording happens only inside a project, because it writes into the project's folder and appends there.
- The Watchlist may grow past 1,024 values.
- The Plot's ring memory may grow past 64 MB, since this runs on a PC. The Plot itself keeps at most 16 curves.
- UR-1 stays a plan until the owner says otherwise.
- The project becomes a file, and that is the very last item.
- The ~5 ms each exchange waited for the session's timer is fixed in [SDK #62](https://github.com/shpegun60/telemetry-sdk/pull/62). With it, a 1,024-value Watchlist cycle drops from 498 to 41 ms on Windows.

The architect and the designer reviewed the plan that day. This is the order taken from their reviews:
1. LP-1e, the Plot's values.
2. LP-1f, curve settings.
3. SDK-2, an idle process.
4. CH-1, client hygiene.
5. LP-1g, plotting from the Watchlist.
   FL-1, the lifecycle of device files, added the same day by the owner, runs beside it.
6. WL-7, limits.
7. LP-1's history reader with Clear recordings.
8. LP-1's seam into this run's recording.
9. Trend drawn by the same component, which takes in TR-2.
10. BA-3, polish.
11. UR-1, when the owner says.
12. PF-1, the project as a file.

## Slices

One reviewable change each. The pull-request links below describe earlier work.

| ID | Slice | Where | Depends on | Status |
| --- | --- | --- | --- | --- |
| S0-A | Trend repair: rows inserted rather than reset; numeric, "exact" and status-code roles; Trend uses them instead of parsing text | UX [#48](https://github.com/shpegun60/telemetry-ux/pull/48) | — | merged |
| S0-B | Endpoint header fits a 280 px dock, tested at that width | UX [#49](https://github.com/shpegun60/telemetry-ux/pull/49) | — | merged |
| S0-C | Docking example: KDDockWidgets pin, licence, build, restore checks that can fail | UX [#54](https://github.com/shpegun60/telemetry-ux/pull/54) | S0-A | merged |
| S0-D | `EncodedProfile.hpp` compiles on its own | SDK [#46](https://github.com/shpegun60/telemetry-sdk/pull/46) | — | merged |
| S0-F | A selected Command no longer holds the Watchlist; refusals say why; one row limit of 1024 | UX [#51](https://github.com/shpegun60/telemetry-ux/pull/51), [#55](https://github.com/shpegun60/telemetry-ux/pull/55) | S0-A | implemented for Session-backed Dynamic; Static retains its documented draft restriction |
| W-1 | Writing while the Watchlist polls: writes first, one portion at most in the queue, the written Field read again at once; interval 0 = continuous at low priority | UX [#55](https://github.com/shpegun60/telemetry-ux/pull/55) | S0-F | implemented for Session-backed Dynamic |
| W-2 | Write a watched Field from its row (Live Expressions with writing; only Fields are ever watched) | UX [#57](https://github.com/shpegun60/telemetry-ux/pull/57) | W-1, S4-H | implemented for Session-backed Dynamic; the full S4-H table is separate |
| V-1 | Compatible patch of the same minor accepted; a package older than the requested version is refused, explicit EXACT remains strict | SDK `306f54e`; earlier [#47](https://github.com/shpegun60/telemetry-sdk/pull/47), UX [#58](https://github.com/shpegun60/telemetry-ux/pull/58) | — | implemented; relocated package and version cases checked |
| C1 | This repository: the program, the emulated device built in, every check in `tests/run_all.py` | telemetry-qt-client | — | done |
| C2 | Connection methods: `ConnectionMethod` and its list; TCP and the emulated device as subclasses; the selector, its panel, the start card and Recent built from them | telemetry-qt-client | C1 | merged ([#1](https://github.com/shpegun60/telemetry-qt-client/pull/1)); the SDK steps (links, framings, `ConnectionSession::connect(transport)`, serial) follow in [CONNECTION_METHODS.md](CONNECTION_METHODS.md) |
| B1–B5 | Static provider out of QML and the web; its required checks retired with it | UX | — | planned ([CLIENT_SYMMETRY.md](CLIENT_SYMMETRY.md)) |
| A1–A8 | Static and Dynamic symmetric in the SDK: grouped reads, statuses, outcomes, convenience | SDK | — | partial foundations; convenience and failure-contract work remains ([CLIENT_SYMMETRY.md](CLIENT_SYMMETRY.md)) |
| S1-A | Host TCP device server in the SDK; the emulated device and the examples use it instead of their own glue | SDK, then UX and this repository | — | portable TCP profile parser exists; a reusable ready host socket server is not implemented |
| S1-B | QML `TelemetrySession`; panels take `session:`; Trend history creatable from QML; one `TelemetryUX::qml` target | UX | S0-F | planned |
| S1-C | Access by name: `field(path)`, `watchPaths([...])` | UX | S1-B | planned |
| S1-D | `qt-device` starter; the 15-minute page; documentation snippets compiled in CI | SDK, UX | S1-A, S1-B | planned |
| S2-B | One behavioural test suite for both SDK clients; then freeze the panel and provider API | SDK, UX | B1–B5, A1–A8 | conformance foundation exists; shared negative cases and API freeze remain |
| S3-A | Watch struct members: one read, several rows. The owner asked on 14 November 2026 why a struct in the Device tree has no watch box: the Watchlist and the recording keep one number of at most 8 bytes per Field, so a struct (`device.Config`, three members, 9 bytes) has nowhere to go, and a group holding only such Fields shows no box either. The owner's answer: split the struct into its members. Every scalar member gets a box of its own (`Config.Gain`, `Config.Enabled`), the struct's box becomes the tri-state box of a group over them, and the Watchlist holds each member as its own row; members of one struct share one read of it, a write to a member writes the struct with the other members as last read, and each member is recorded as its own series, which needs a member column in the recording schema. Later the same day the owner widened it: "I want to be able to add every Field to the Watchlist, except Commands and Services" - every scalar leaf at any depth, a struct's members and an array's elements included (`device.Config.Gain`, `data.Samples[3]`), and a struct's or array's box adds all its leaves at once. Built on 14 November 2026: every struct, member, element and range row has a three-state box over its values; the Watchlist keys a value as `id | (1 + leaf ordinal) << 32`, reads all of one Field's watched values with one FieldRead, writes a value by writing its Field ("Write all"), records each as a series (recording v4) and saves it by path (project Watchlist v2). Changing the Watchlist while it polls is still refused (the Details family's fix 8) | UX, this repository | B1–B5 | done |
| Fix 8 | The Watchlist takes changes while it polls: Device tree boxes, add, remove, Undo and Clear work between two reads, a new row shows "Next read", and a recording carries on as a new session whose reason is "watchlist" (a change undone before the next read starts none). Built 14 November 2026 | UX and Client | S3-A | done |
| WL-2 | The Watchlist in two views. The owner, 14 November 2026: "maybe the Watchlist in two views too: one with everything unfolded as it is, group.struct.field, nested as deep as it goes, and the second as a tree?" **List**, as today: one row per watched value with its whole path (`device.Config.Gain`, a struct within a struct to any depth), sortable, filterable and copied as it reads. **Tree**: the same rows grouped by their path - group, struct, member - folding as the Device tree does, a struct's members under it (they share one read, S3-A); with W-2's writing in the row this is the Live Expressions view of STM32CubeIDE (Eclipse), as the owner put it. One switch in the Watchlist's header chooses; the choice is the view's, never the data's: polling, writes, recording and the saved Watchlist are the same in both. **Built 14 November 2026** in two parts: WL-2a, the rows in the row family's columns (Name, Value, Type, rw, Status), and WL-2b, the List | Tree switch with folding, a folded struct's summary, removing a node's values with Undo and an editor that stays open while the list changes (telemetry-ux #83, #84); the Client saves the view and its folds with the project (PROJECTS.md). **WL-2c built 15 November 2026**: several rows selected at once (click, Shift, Ctrl, Ctrl+A, keys) with Delete, Copy and Number format on the selection, one change and one Undo (telemetry-ux [#91](https://github.com/shpegun60/telemetry-ux/pull/91)), and the Name header sorting the rows A-Z without moving the data (telemetry-ux [#92](https://github.com/shpegun60/telemetry-ux/pull/92)); the Client saves the sorted view with the project | UX, this repository | S3-A | done |
| WL-3 | The Watchlist's number format, chosen simply. The owner, 14 November 2026: "can the Watchlist's mode just be chosen somewhere, and the format hex / dec / original, to see how the numbers are represented?" The view (WL-2's list or tree) from a switch in the Watchlist's header; the format for the whole Watchlist from the same header, and for one row from its menu, as Live Expressions' Number Format: **Original** (as the type means it: f32 as a decimal fraction, an enum by name, a bool as true/false), **Dec** (integers in decimal, an enum by its code), **Hex** (`0x00E6`; f32 and f64 as their raw bits, `0x43660000`, to see what the memory holds); no binary form (the owner: not needed). The format is the view's only: the recording keeps raw bytes, Trend plots values, a copy takes what is shown, a write accepts any of the forms. The choice is saved with the project's Watchlist. **Built 14 November 2026** (telemetry-ux #85): Original | Dec | Hex in the Watchlist's toolbar (one "Hex ▾" button when narrow), a row menu whose Number format gives a row - or every value under a node - its own form, forms made from each reading's exact bits, a row's own form remembered by path, hex accepted by a write whatever is shown (a NaN whose payload a write can't keep is refused); the Client saves the form and the rows' own with the project's view. Left for WL-3b: the "= 0x40000000" line while typing, range errors in the row's form, enum choices' codes in the row's form, one tab stop per segment group | UX, this repository | WL-2 | done: the format per Watchlist and per row (UX #85), what a typed value would write and why not, and Reset number formats to Original with Undo (UX [#90](https://github.com/shpegun60/telemetry-ux/pull/90)); a mark that rows have formats of their own is WL-3c |
| WL-4 | Add to the Watchlist by its path, as Eclipse's Live Expressions "Add new expression". The owner, 14 November 2026: "a + in the Watchlist as in Eclipse, to paste a path as text; and in the tree the path must be copyable - then the Watchlist is as close to Eclipse as it gets." A **+** row at the Watchlist's end takes a path typed or pasted (`device.Config.Gain`, `data.Samples[3]`, several at once one per line), completes it from the descriptor as it is typed, and adds what it names - a struct or an array adds its leaves. A path the device does not have stays as a row that says so, and comes alive when a device that has it connects. The tree copies a row's path with Ctrl+C and Alt+Shift+C, as values.bin does, besides its menu's Copy path, members and elements included. Paths are the words saved with a project's Watchlist. Design for S3-A, WL-2, WL-3 and WL-4: [WATCHLIST_DESIGN.md](WATCHLIST_DESIGN.md) | UX, this repository | S3-A | done: paths copied from the tree and the Watchlist ([UX #86](https://github.com/shpegun60/telemetry-ux/pull/86)), the "+" row that adds by path with completion ([#87](https://github.com/shpegun60/telemetry-ux/pull/87)), rows for paths the device lacks, kept across a disconnect ([#88](https://github.com/shpegun60/telemetry-ux/pull/88)); what is left is WL-8 |
| WL-5 | The row editor, from the designer's check of S3-A's member writes (14 November 2026): while a row is edited and the Watchlist polls, line 1 shows the live reading, "Now 1.48" in the fixed face beside the name (a failing read its status word in `warning`); an outcome whose read-back differs, or that could not be read back, stands out from a confirmed write (`textPrimary` against `textSecondary`, which needs the provider to say which); and F2 on a row that can't be written says why - "Changes are off. Allow changes to write device.Config.Gain." with Allow changes, or "device.Voltage is read only." | UX [#97](https://github.com/shpegun60/telemetry-ux/pull/97) | S3-A | done |
| WL-6 | The Watchlist at its limit, and its pace said in words. The owner, 14 November 2026: "what if the Watchlist had 100 000 parameters?" Today it holds 1 024 values, added all or nothing with the room in words. The SDK note [What a read costs on the wire](https://github.com/shpegun60/telemetry-sdk/blob/main/doc/ReadCost.md) computes the cost: 1 024 scalars need 32 ReadMany exchanges and at least 1.6 s of airtime a cycle at 115 200 baud, so a 1 s interval cannot be kept there. Planned: measure 32/256/1 024 values on the demo device (processor, frame time, recording rate, database growth); read the Watchlist's struct Fields in one Batch where the device offers it (one exchange instead of one a struct); and say the pace - the status line gives the measured cycle ("1 024 values, 0.4 s a cycle"), and when cycles run longer than the interval, what is really achieved and how to keep up ("read every 2 s"), in the quiet colour, never a warning on the rows. The limit is raised only on the owner's decision with those numbers. **Built 15 November 2026**: a Batch of FieldReads only counts as a read, not a possible mutation (telemetry-sdk [#61](https://github.com/shpegun60/telemetry-sdk/pull/61)); the Watchlist plans its reads in `ReadPortions`, reads two or more struct and array Fields in one Batch, and says its pace ("A cycle of 65 values takes 410 ms"; behind, "Every 2 s, not 1 s: …") in its status line, shown even where the status is hidden (telemetry-ux [#95](https://github.com/shpegun60/telemetry-ux/pull/95)); the Client records a Field of a Batch (recording version 5), says the achieved period in the status bar and the polling chip when behind, and its device gained a `--watch-load` profile; the numbers at 32, 256 and 1 024 values are in [WATCHLIST_SCALE.md](WATCHLIST_SCALE.md): every interval kept on TCP, the GUI never more than 5 ms late, 1 024 mixed values 44 ms a cycle against 158 ms for scalars, and an exchange's 5 ms on localhost measured to be the SDK session's 5 ms processing timer. Left: recording at 1 024 rows, the serial link, and the session reacting to replies instead of its timer (an SDK change for the owner) | UX, this repository | WL-4 | done |
| BA-1 | Add to the Batch by name or path, as the Watchlist's "+" row does. The owner, 14 November 2026: "today I click a Field and then + in the Batch window; I would also like, as in the Watchlist, to find a Field, a Command or a Service just by its name or path." A "+" row at the end of the Batch window takes a name or a path typed or pasted (`device.Config.Gain`, `control.Execute`, several at once one per line), completes it from the descriptor as it is typed - Fields, Commands and Services alike, each with its kind and type - and Enter adds what it names as Batch items, the same as choosing it in the tree and pressing "+". A name that is not a whole path (`Gain`) offers the paths that end with it. It reuses the Watchlist's add row (WL-4b), generalised over what a path may name and what Enter does | UX [#89](https://github.com/shpegun60/telemetry-ux/pull/89), this repository (the Batch check builds a Batch by path against the emulator) | WL-4 | done |
| BA-2 | A Command's or a Service's values typed in the Batch's "+" row. The owner, 15 November 2026: "I can neither put, select nor find commands or services in the Batch." After the path come the values as `name=value` (`control.SetEnabled enabled=true`, `control.Scale value=2 factor=3`), checked as Details checks them - decimal, hex, true/false, ranges, enum names or codes - and sent as typed. One argument may go without its name; several are never paired by order: Enter writes the names in, or the next missing `name=`, and adds only when every value is valid. The suggestions offer the named signature, then the arguments not given yet, then a bool's or an enum's values. Ctrl+Enter selects the endpoint with the values typed in its draft; an argument that is a struct or an array is left to Details. An item is named with its values as typed, so it pastes back. Undo of an add goes with UR-1 | UX [#97](https://github.com/shpegun60/telemetry-ux/pull/97), this repository (the Batch check runs a typed Command and Service against the emulator and decodes their replies) | BA-1 | done |
| UR-1 | One Undo and Redo for the whole window. The owner, 14 November 2026, of the toolbar's Undo and Redo: "if you write a centralised undo/redo, then the Undo can go from every window and this toolbar is used." Today the toolbar's Undo/Redo and Edit > Undo/Redo act only on the Viewer's file, and the Watchlist and the Device tree keep one step of their own behind inline "· Undo" links. Planned: the toolbar, Edit > Undo/Redo and Ctrl+Z/Ctrl+Y over one history with Redo and several steps - a stack per document (the Viewer's file, the Watchlist with the tree's boxes and the number formats, the Batch list) - each step named in the tooltip ("Undo: Reset number formats"); writes to the device, Commands and Batch runs are never on it. Open for the owner: one history for the window or one per window by focus, and whether the inline links go | UX, this repository | WL-3b | built by 17 November 2026: one history for the window - the core with the Watchlist and files ([UX #115](https://github.com/shpegun60/telemetry-ux/pull/115)), the live Plot ([UX #116](https://github.com/shpegun60/telemetry-ux/pull/116)), the Batch ([UX #118](https://github.com/shpegun60/telemetry-ux/pull/118)), the panels and one Ctrl+Z ([UX #127](https://github.com/shpegun60/telemetry-ux/pull/127)), merged through the trains [UX #128](https://github.com/shpegun60/telemetry-ux/pull/128) and [UX #138](https://github.com/shpegun60/telemetry-ux/pull/138); in the Client the history ([client #64](https://github.com/shpegun60/telemetry-qt-client/pull/64)), the router, Edit menu, toolbar and palette ([client #66](https://github.com/shpegun60/telemetry-qt-client/pull/66)), merged through [client #70](https://github.com/shpegun60/telemetry-qt-client/pull/70). A value edited back to what it was is no undo step ([UX #142](https://github.com/shpegun60/telemetry-ux/pull/142)). Left: the Client-B slice was not started; the note when a Batch is executed is untested; undone rows are not selected; the outcome of the Batch's Clear goes with BA-4; the Plot's notice is not yet an UndoNotice; undo of the Trend's curve changes (see TR-2) |
| TR-2 | Trend's time in words a person reads. The owner asked on 14 November 2026 how Trend shows time. Today the axis is seconds from the run's start, on the PC's monotonic clock at each reply's arrival - one time for every value of one read, the owner's choice over a device time - and the cursor shows values without their time, though every batch is recorded with the PC's UTC. First the cursor says when: "t = 4.000 s · 12:04:31.250". Then a switch for the axis: from the run's start, or the time of day (12:04:31), to set a curve beside the Log. The owner, the same day: "so everything is readable; and modes - from the run's start, the last 1 hour, 24 hours, 7 days - analysing everything at once is hard": range presets Whole run, Last 1 h, Last 24 h, Last 7 d (a window ending now that follows new data under Follow latest), zoom and pan from any of them, axis labels formatted for the span (seconds, m:ss, h:mm:ss, HH:mm, a day and time); the designer decides their look Simplified by the owner, 14 November 2026: Trend covers the time the program has been running (this run and its sessions), times read as a person reads them; no 24 h or 7 d presets, no thinning. | this repository | — | built on the Plot by 17 November 2026: the library shows a recorded run on the Plot's view ([UX #121](https://github.com/shpegun60/telemetry-ux/pull/121), [UX #136](https://github.com/shpegun60/telemetry-ux/pull/136)), the Client's Trend on it ([client #67](https://github.com/shpegun60/telemetry-qt-client/pull/67) through [client #70](https://github.com/shpegun60/telemetry-qt-client/pull/70)) with a narrow header and lanes ([UX #138](https://github.com/shpegun60/telemetry-ux/pull/138)); reads waiting for the next commit are no longer counted as lost, and the tag says Recording, Reads not saved or Partial with the counts in its tooltip ([client #74](https://github.com/shpegun60/telemetry-qt-client/pull/74), [client #76](https://github.com/shpegun60/telemetry-qt-client/pull/76)); "From another run" overlays a value of an earlier run ([UX #146](https://github.com/shpegun60/telemetry-ux/pull/146), [client #79](https://github.com/shpegun60/telemetry-qt-client/pull/79)). Left: overlaid values are not saved with the project; the CSV and the Measure "at" times of an overlay on "From run start" are not checked; Measure past 16k readings needs a worker; pins are not saved with the run; "Open in Trend" from a curve; undo of the Trend's curve changes; whether the header jump is gone (own row below) |
| LP-1 | A live **Plot** dock beside Trend, so "what is now" and "what was" never mix. The owner, 14 November 2026: "maybe split Trends and Graphs: one shows only what we receive now, Trends the long periods"; the designer and the architect both recommended the split, and the owner chose two separate docks, the curves added by hand as in Trend. The Plot draws what the Watchlist receives, from memory: a ring per curve (UX `LiveTraces`, fed by the provider's completed frames with each reply's PC time), the last 10 minutes, raw points, never thinned; no database and no project needed. It opens at 60 s, the zoom pictograms span 10 s to 10 min, Hold (H) freezes the picture while reads go on; its axis reads "Time before now" (−60 … now) and its cursor the time of day. "Open in Trend" carries the curve and the moment to the recorded history (same Field by path, same colour, 24 h, crosshair there). One plot component serves both (HistoryPlot moved into UX as `TracePlot`, so UX depends on QtGraphs). A new dock resets saved layouts to the defaults once. Designs: [TREND_AND_PLOT.md](TREND_AND_PLOT.md) Decided by the owner on 14 November 2026, after the designer compared J-Scope, Keil, IAR, Ozone, MPLAB, STM32CubeMonitor, the Arduino plotter and Cortex-Debug (every one shows live and recent data in one view): **one graph** replaces the two docks - it follows the newest readings - a **Follow** toggle the user ticks keeps the window moving with them, and unticked it holds still - and it stops following by itself when panned, zoomed or paused (reading goes on) and returns with the toggle or End, and scrolling back moves from each value's in-memory ring (the last 10 minutes, owned by the Watchlist value, so closing or hiding a curve never loses data) into the recording of this run; time of day on the axis, milliseconds when zoomed in; `10 s | 1 min | 10 min | All`; a cursor with a pinned reference and deltas; booleans and enums in lanes. The Trend dock stays as the viewer of earlier runs. Recordings are never deleted automatically: the user deletes them, by file or by a "Clear recordings" command. The design is in the designer's research of that day; the graphs' slowness the owner noticed is profiled while they are rebuilt | UX [#98](https://github.com/shpegun60/telemetry-ux/pull/98), [#99](https://github.com/shpegun60/telemetry-ux/pull/99), [#100](https://github.com/shpegun60/telemetry-ux/pull/100), this repository | the current pass | in progress: the history reader and Clear recordings are built (slice 7 of the order of 15 November) - one reader for the program, one worker thread and one connection per recording kept across queries, the schema checked once, a newer query on a curve's lane taking an older one's place, ranges as three arrays, and a gap lookup that no longer grows with the recording: Follow of 16 curves at 100 Hz refreshes in 107 ms where it took 4.1 s, at 10 Hz in 25 ms where it took 128 ms, the same results to the bit ([RECORDING_STORAGE.md](RECORDING_STORAGE.md#reading-cost)); File > Clear recordings asks with the runs, files and size on disk, refuses while recording, and leaves no file, connection or lock behind ([HISTORY.md](HISTORY.md#clear-recordings)); the GUI thread's 55 ms a refresh at 100 Hz (a QVariantMap per point) is left to Trend on the Plot's component; the fourth slice is built - booleans and enums each in a lane of its own under the numbers, a bool a band while true, an enum a band per state with its name ([UX #101](https://github.com/shpegun60/telemetry-ux/pull/101)), then LP-1e and LP-1f below; the third slice is built - a cursor snapped to the nearest reading, its time under the axis ("12.4 s ago" while following), each chip's value there, a reference pinned by a click or Enter with the time and every value's difference from it; the second slice is built - presets 10 s, 1 min, 10 min and All, a drag pans, the wheel zooms about the pointer, the keys move it (arrows, + and -, Home, End, Space/H, 1-4), and a chip says how far behind the newest reading a held view is; the first slice is built - every watched value's last ten minutes kept in memory by its path (64 MB in all), Plot in the Watchlist row's menu, a Plot dock in front of Trend in Measure drawing the plotted values over the time of day with Follow, raw or per pixel past two readings a pixel; the plan of the next slices (presets and panning, cursor and reference, lanes, the seam into this run's recording, Trend on the same component) is the architect's of 15 November 2026 |
| LP-1e | The Plot's values, by hand and fitted to one curve. The owner, 15 November 2026: "I can't zoom in on one graph - you fixed the Y axis". Auto fits every number in view; Ctrl and the wheel, the wheel over the value labels, a drag there or Up and Down make it Manual, kept through Follow and the presets; A, a double-click on the labels or "Auto (A)" fit again. A click on a chip's name fits the values to that curve ("Fitted to device.Current"). The cursor's chip keeps clear of the reference's | UX | LP-1d | built ([UX #102](https://github.com/shpegun60/telemetry-ux/pull/102)) |
| LP-1f | Curve settings on the Plot, as Trend had them. The owner, 15 November 2026: "you removed the settings - one could choose the colour and kx+b - bring them back", and "show the measurement points". A chip menu (Focus, Hide, Show points, Curve settings…, Remove), a popover with Trend's words (16 swatches, Multiplier, Offset, Reset). kx+b is applied when drawing, while the rings keep raw readings. A transformed curve carries a "×100 +0.5" tag, and its chip keeps the raw reading. Points are a Plot-wide default with a per-curve override, drawn only while readings are 3 px apart. The owner, 15 November 2026: the Plot keeps the curves the user chose - the plotted values, with each one's settings, are saved with the project and plotted again when it opens | UX, this repository | LP-1e | built ([UX #103](https://github.com/shpegun60/telemetry-ux/pull/103)); a project keeps the chosen curves, in order, with their looks (`livePlot` in the project state) |
| SDK-2 | An idle process: a Configurator's refresh and apply, submitted to the Workbench directly, also pump; `progressed()` only when a pass changed something; the 5 ms timer becomes a 50-100 ms backstop; the ReadCost note links [WATCHLIST_SCALE.md](WATCHLIST_SCALE.md). Re-measured on TCP and on the NUCLEO | SDK, this repository | SDK #62 | in progress: an exchange no longer waits for the timer ([SDK #62](https://github.com/shpegun60/telemetry-sdk/pull/62), in this pin); the idle backstop follows |
| CH-1 | Client hygiene. A project folder deeper than about 186 characters cannot record: embed the longPathAware manifest through a windres `.rc` and check with a deep folder. Also half a day on the "Emulated device" check, which fails about half of its runs with "items in the process of being created at engine destruction" (on main too) | this repository | - | done: a deep project records and reads back ([#47](https://github.com/shpegun60/telemetry-qt-client/pull/47): SQLite and the recording lock take the extended-length path, without a manifest; the project lock too in PF-1a); the "Emulated device" check no longer fails (34 of 90 runs before, 0 of 120 after: the Watchlist creates no row in the background, [UX #112](https://github.com/shpegun60/telemetry-ux/pull/112), [#53](https://github.com/shpegun60/telemetry-qt-client/pull/53)) |
| LP-1g | Plotting from the Watchlist and reading gaps. Ctrl+P and "Plot N values" act on the selection; the Plot has a context menu (Follow, Pin reference here, Remove reference, Remove all curves); rows can be dragged onto it; a stop or a disconnect is drawn as a band ("Disconnected 12:05:10"); a value no longer watched says "not read since …" | UX | LP-1f | done: Ctrl+P, "Plot N values" on a selection or a node, text refused in words, the graph's menu (Follow, Pin reference here, Remove reference, Remove all curves) ([UX #104](https://github.com/shpegun60/telemetry-ux/pull/104)); a band where nothing was read ("Watchlist stopped 12:05:10", "Disconnected 12:05:10") and "not read since …" for a value taken out of the Watchlist ([UX #107](https://github.com/shpegun60/telemetry-ux/pull/107)). Rows of the Watchlist and of the Device tree, a branch whole, are dragged onto the Plot and the Watchlist ([UX #119](https://github.com/shpegun60/telemetry-ux/pull/119)): the lists no longer scroll by a mouse drag (the wheel, the scroll bar and the keys still do), so a row is dragged from anywhere on it; the designer kept it so, without a grip |
| LP-2 | Several Plot windows. The owner, 20 November 2026: "could several windows with Plots be spawned, so that I see some parameters in one window and others in another, and drag into them, for example from the Watchlist". A "New Plot" command (View menu, the Plot tab's menu, the command palette) opens another Plot dock - "Plot 2", "Plot 3", renamable - that docks, tabs or floats like any other; each has its own curves, span, follow, axis, pins, Measure table and look; a row dragged from the Watchlist or the Device tree goes to the Plot it is dropped on, and Ctrl+P asks which Plot (or the last one used). The readings stay shared: one ring per watched path in WatchTraces, so a value drawn in two Plots costs its readings once; what moves into each view is the plotted set and the view state now held for the one Plot (capture/restore, the undo kinds plot.curves, plot.look and plot.stack become per Plot). The project saves every Plot window with its curves and its place in the layout; the 16-curve limit is per Plot. The architect plans the split of the plotted set from the rings first | UX TracePlot/WatchTraces; Client docks and project | LP-1, UR-1 | planned |
| AN-1 | The Plot's tools for analysing a run. The owner, 15 November 2026: "the graphs must be as convenient as possible, the user will analyse everything with them." Zoom to a box (Ctrl and a drag) and Back to the view before (Backspace, Alt+Left); Copy picture, Copy values and Save values as CSV; Measure (M), a table of every curve over the view or between two pins - the value at the cursor, at the end or the newest, its change from the reference, Min, Max, Mean, Pk-pk and Std dev, a state's share of the time and its changes - with Min and Max putting the cursor on their reading; an end pinned after the reference (Shift and a click) and the range between them shaded; the next or previous change of a state (Ctrl+Right, Ctrl+Left) and a curve's extremes; the time axis From start or Time of day | UX | LP-1g | built: the analysis tools ([UX #122](https://github.com/shpegun60/telemetry-ux/pull/122)), the designer's ten fixes ([UX #126](https://github.com/shpegun60/telemetry-ux/pull/126), [UX #128](https://github.com/shpegun60/telemetry-ux/pull/128)), the header fitted to a narrow dock ([UX #130](https://github.com/shpegun60/telemetry-ux/pull/130)) and then kept from folding as a host's text changes ([UX #140](https://github.com/shpegun60/telemetry-ux/pull/140)), and the designer's later list - measure tooltips, a warning when the reference is older than the readings kept, pins grouped, gaps on hover, keys ([UX #144](https://github.com/shpegun60/telemetry-ux/pull/144)); merged through [UX #138](https://github.com/shpegun60/telemetry-ux/pull/138). Numbers stacked in lanes, each with its own axis (L, the graph menu; [UX #133](https://github.com/shpegun60/telemetry-ux/pull/133) through [#138](https://github.com/shpegun60/telemetry-ux/pull/138)); the designer's list B - the Measure column tooltips, the warning when the reference is older than the readings kept, failed reads in the range caption, the pins grouped in the menu, the Save dialog's title, gap tooltips, no change shown for a state, the Menu key to Min and Max, the end chip that stands for both pins when they crowd ([UX #144](https://github.com/shpegun60/telemetry-ux/pull/144)). Left: a drag image and a drag held over the Plot's tab; then hold on a condition, markers, edge columns, derived curves and X-Y |
| FL-1 | The lifecycle of device files. The owner, 15 November 2026: "I can edit a file, for example the descriptor, and save it - it is unclear whether files are kept locally or not; when I changed the descriptor and wrote it I saw an error that the descriptor is wrong", and "don't hide these icons". The architect traced it: opening reads the device's file into the project's copy, Save writes only that copy, the descriptor can never be written to the device, and a hex edit breaks its fingerprint, so the copy no longer decodes and nor does values.bin beside it. In slices: the section buttons always shown, with the reason when disabled; errors in words; the protocol files read-only in the device's folder ("Save a copy as…" to experiment); a question before reading the device again replaces a copy saved in the project; the copy's state in the Viewer footer ("Same as the device's · read 12:04", "Saved in the project · 3 bytes differ") with a `≠` mark in the trees; the firmware's descriptor changed on connect. Words by the designer | UX, this repository | - | done: four slices ([UX #105](https://github.com/shpegun60/telemetry-ux/pull/105)-[#110](https://github.com/shpegun60/telemetry-ux/pull/110), client [#48](https://github.com/shpegun60/telemetry-qt-client/pull/48)-[#52](https://github.com/shpegun60/telemetry-qt-client/pull/52)), then FL-1e and FL-1f ([UX #132](https://github.com/shpegun60/telemetry-ux/pull/132), [client #69](https://github.com/shpegun60/telemetry-qt-client/pull/69); merged through [UX #138](https://github.com/shpegun60/telemetry-ux/pull/138) and [client #70](https://github.com/shpegun60/telemetry-qt-client/pull/70)): the copy's state first in the Viewer's footer, announced when it changes; Save in the project, Read again from the device, Save a copy as...; a `≠` in both trees; `.device-bytes` hidden; one document from either tree; an earlier firmware's descriptor kept as a device version on connect, with the banner "This descriptor is not the connected device's"; a downloaded descriptor checked against the one read at connect ([DEVICE_FILES.md](DEVICE_FILES.md#the-state-line-the-marks-and-one-document-fl-1e)). Left: the Device files check failed only in the full run on 15-17 November and passed alone (a test-order flake, not an FL-1 defect; not established) |
| WL-7 | Limits. The Watchlist grows past 1,024 values and the ring memory past 64 MB, with the drop order (rings of values no longer watched first) and the lifetimes of LP-1 slice 6. The Plot stays at 16 curves. The measurement harness (PlotMeasure at 16 curves, recording at the new limit) gives Trend its baseline before it moves | UX, this repository | SDK-2, CH-1 | done: the Watchlist holds 8192 values and the rings 256 MB ([UX #109](https://github.com/shpegun60/telemetry-ux/pull/109)); measured at 4096 and 8192 ([WATCHLIST_SCALE.md](WATCHLIST_SCALE.md)): 8192 values a cycle of 340-370 ms on TCP, a one-second interval kept, the GUI's p95 lag 1-2 ms |
| WL-8 | The Watchlist's leftovers from WL-3b, WL-4b and WL-4d, checked against the code on 15 November 2026: a value out of range said in the row's form ("Enter a number from 0 to 65535 (0x0000 to 0xFFFF).") instead of "has more digits than a u16 holds"; an enum's choices with their codes in hex when the row shows hex; polling that resumes by itself when the same device comes back; paths typed and kept with no device connected; Undo of values removed while offline; group names with dots ("power.meter") completed in the "+" row | UX | WL-4, UR-1 | built: the leftovers of WL-3b, WL-4b and WL-4d ([UX #134](https://github.com/shpegun60/telemetry-ux/pull/134), merged through [UX #138](https://github.com/shpegun60/telemetry-ux/pull/138)). Left: each item has not been checked again on the instrument's own device; none is known open |
| WL-9 | The Watchlist worked through with the designer - editing, looks and what it says. The owner, 18 November 2026: "work out the Watchlist: writing, that it is beautiful, and the output of information". Known points: a struct's members show no rw although the struct says rw; an enum or a bool shows its code beside its word in the row as the choice list does ("false (0)", "Idle (2)"), and the number format (Dec, Hex) changes only the code in brackets ("Idle (0x02)") while the word stays; the edited row's one quiet line (a refusal such as "out of range for u32") is never cut at the row's edge; a value the device refused stays in the cell marked refused and the Field is read once to show what the device holds; the row editor as designed in DT-1. A design pass with qt-ui-design first, then one implementation slice | UX, this repository | DT-1, WL-8 | built 20 November 2026 ([UX #153](https://github.com/shpegun60/telemetry-ux/pull/153), [client #93](https://github.com/shpegun60/telemetry-qt-client/pull/93)), with the Device tree's kinds ([UX #152](https://github.com/shpegun60/telemetry-ux/pull/152), [client #92](https://github.com/shpegun60/telemetry-qt-client/pull/92)). After a write a stopped Watchlist reads every row once, quietly, not only the written Field (otherwise the other rows read Stale). Left: one unexplained access violation of the bulk-selection check on one full run (passed 15 times alone) |
| WL-9b | A refused value can be edited again. The owner's screenshot, 21 November 2026 (33.png): device/Config.Gain written 444, refused, the row shows the struck "444" with "Refused: the device does not take this value - device holds 1", and after that no new value can be entered in the row. WL-9 C4 says F2, a double-click or Enter reopens the held text, selected, as typed, and Esc drops it. Leads, not checked: while held, ValueCell lies over the Value cell with openOnClick off, so a double-click may miss the TapHandler beneath; or startEdit()/begin() refuse while held (editing, canOpen). One qml_layout check reproduces it: a refused write, then double-click, F2, Enter and the pencil in the Tree and the List views, then a valid value written and the held text cleared | UX WatchlistPanel, ValueCell | WL-9 | planned |
| WL-10 | The Watchlist's "+" completes in the old grammar. The owner's screenshot, 21 November 2026 (38.png): picking a group in the completion list writes "measure/." - the new separator "/" from part A (UX #154) followed by the old "." that completion still appends after a group; the line under it then says "Write a path such as device/Config.Gain or data/Samples[3]". Picking a group must give "measure/" and list its endpoints; picking an endpoint gives "measure/Voltage", and "." follows only an endpoint whose value has members. Part B of the Device tree is already moving the Watchlist's bindings and completion to full paths; this row checks that it covers this case, with a qml_layout check: complete a group, a subgroup, an endpoint, a member and an element. Found in the code: the Watchlist's completion appends "." after a node with children (DynamicWatchlist.cpp:1731, the flat grammar). The Batch's "+" (owner: "check the Batch too") searches whole endpoints through path_grammar::canonicalPrefix and has no group rows (DynamicConfiguratorProvider.cpp:2381-2387), so by the code it should not write "measure/." - not run; the same check covers it: typing "measure/" and "meas" lists measure's endpoints, picking one adds that item, and a member path adds the member. The owner, the same day: "there must be the same logic - but the Watchlist takes only Fields and the Batch everything that can be there - work it out with the designer and the skills so it is convenient for the user". So this becomes one add-by-path component shared by the Watchlist and the Batch (and the Plot if the design says so): one grammar and navigation at any depth (a group gives "measure/" and lists its children, an endpoint its full path, "." and "[" only where members or elements exist, segment matching as in the tree's find), each target taking only what it can (Watchlist: Fields, members, elements; Batch: Fields, Commands, Services with their arguments), suggestion rows with the kind glyph, path label, scope::name type and rw, and one C++ completion model. A design pass with qt-ui-design first (plan section 17), then one slice | UX WatchlistPanel and BatchPanel completion | DT part B | planned |
| BA-3 | Batch polish, the BA-2 and WL-4d follow-ups in one change. Select the new item after an add; a tooltip on a long item name; Commands and Services added from Details named with their values; a name two endpoints share typed with values; the designer's further accessible words. Undo of Batch adds goes into UR-1 | UX | Trend on TracePlot | done: the new item current and in view, names whole on hover, accessible item names, "Fill in Details" by pointer ([UX #111](https://github.com/shpegun60/telemetry-ux/pull/111)); items from Details named with their values (BA-4a below) and the Undo of adds ([UX #118](https://github.com/shpegun60/telemetry-ux/pull/118)). Left: nothing of its own; what remains of the Batch is in BA-4 |
| BA-4 | The Batch editor, built on 15-17 November 2026 from the owner's walk through it. The finder: the Batch's "+" lists Fields, Commands and Services under headings, and Enter in "+" adds what is typed. Items carry their values, shown as Details, which is the pane to the right of the list; the pane scrolls when a Request and a Response do not fit. A path dropped onto the Batch is added, and one dragged Field, struct or member is one item, the Field; a group is one item per Field. A row menu with Read and Write, one-line rows with a kind column, drag to reorder, Execute as the accent, the status line in words, and enum and bool choices shown with their codes. Details itself became the editor (the cell is the editor, no Edit button) and reads as the row family | UX, this repository | BA-3, UR-1 | built: Details' cell as the editor ([UX #120](https://github.com/shpegun60/telemetry-ux/pull/120), [client #62](https://github.com/shpegun60/telemetry-qt-client/pull/62)), its visuals ([UX #125](https://github.com/shpegun60/telemetry-ux/pull/125)), items with values ([UX #131](https://github.com/shpegun60/telemetry-ux/pull/131), client [client #68](https://github.com/shpegun60/telemetry-qt-client/pull/68)), the finder ([UX #135](https://github.com/shpegun60/telemetry-ux/pull/135)), rows, drop and menu ([UX #137](https://github.com/shpegun60/telemetry-ux/pull/137), [UX #139](https://github.com/shpegun60/telemetry-ux/pull/139)), one item per Field ([UX #145](https://github.com/shpegun60/telemetry-ux/pull/145)), the pane scrolling and an edit back to its value being no undo step ([UX #142](https://github.com/shpegun60/telemetry-ux/pull/142)); the Client's checks ([client #71](https://github.com/shpegun60/telemetry-qt-client/pull/71), [client #77](https://github.com/shpegun60/telemetry-qt-client/pull/77)). Left: the outcome words still show no codes in every place; Esc while a drag is held; the list does not scroll by itself while dragging; the Batch's Clear outcome; a dock too short for a Request and a Response overflows instead of scrolling |
| DT-1 | The value tree in Details and in the Batch ([UX #143](https://github.com/shpegun60/telemetry-ux/pull/143)). A struct or a Field shows as a tree with its root row ("Config - struct (3)") and a chevron, indent guides, a folded struct's summary ("{gain 1.5, offset 0, ...}") instead of a count, chevrons on every nested level, and arrays past 128 elements as ranges. Everything is folded at first; what the user opens stays open per item and per path while the Batch window is open, and in Details per endpoint while it is shown. The Watchlist edits in place. In every editor Enter or a click away commits and Esc cancels ([UX #141](https://github.com/shpegun60/telemetry-ux/pull/141)); the cell's width follows the pane and the Encoded caption is one line, with the exact value and the hex in its tooltip | UX | BA-4 | built ([UX #143](https://github.com/shpegun60/telemetry-ux/pull/143), client [client #80](https://github.com/shpegun60/telemetry-qt-client/pull/80)). Left: the owner's choice, not built yet - arrays of scalars as a VALUE GRID, 8 values per row with the first index, editable cells, ranges only past 1024; the metadata tree before the first read hides the root row; a BatchAdd test for the fold memory |
| PF-1 | The project as a file. The owner, 15 November 2026: a visible project file the user opens, not a folder (today a FolderDialog and a hidden `.telemetry/project.json`), with the folder beside it holding recordings and files. Takes in S4-I. Designed with the architect and the designer first: the extension, moving existing folder projects, Recent, New/Open/Save as. The owner: the very last item, after UR-1. The model, agreed by the architect and the designer: `bench-a.tproj` inside its folder, which stays the root of every project path; `.telemetry/` keeps this computer's state; one project per folder, none inside another. Slices: PF-1a, one `LocalPath` helper and the project lock past MAX_PATH; PF-1b, the file, the one-way conversion of folder projects (asked once), the in-app New dialog, the start argument, the hidden project file; PF-1c, Close, Recent, the Start card's projects and the remembered connection; PF-1d, Save as; PF-1e, the opt-in file association, after the owner's answers. `ProjectState.generation` changes when another project takes the open one's place; UR-1's Client-A clears its undo history on it | this repository | - | built by 15 November 2026: PF-1a (the `LocalPath` helper and the project lock past MAX_PATH, [client #60](https://github.com/shpegun60/telemetry-qt-client/pull/60)), PF-1b (the file, [client #55](https://github.com/shpegun60/telemetry-qt-client/pull/55)), PF-1c (Close, Recent, the Start card, [client #57](https://github.com/shpegun60/telemetry-qt-client/pull/57)) and PF-1d (Save as, [client #59](https://github.com/shpegun60/telemetry-qt-client/pull/59)), merged through [client #70](https://github.com/shpegun60/telemetry-qt-client/pull/70). Left: PF-1e, the opt-in file association, after the owner's answers |
| FB-1 | Fields larger than one reply (research, 17 November 2026). A Field's token is never split ([DescriptorAndValues.md](https://github.com/shpegun60/telemetry-sdk/blob/main/doc/DescriptorAndValues.md) lines 215-226), so a Field larger than the transport's reply fails with BufferTooSmall, and the protocol caps it at 65535 bytes. Options: the firmware splits big structs into Fields; big data goes as device files (values.bin, chunked); the Client warns at connect ("device.Big is 2 KB, this link carries 512 B at a time"). How a Batch with such a Field behaves is not established | SDK, UX, this repository | - | research |
| NF-1 | Data stops arriving in the Watchlist and the Plot while builds and tests run on the same PC (observed by the owner on 17 November 2026, Emulated device at Continuous). The cause is not established. Not a shared device: each process has its own DemoDevice on port 0, polling does not depend on window activation, and there is no single-instance lock. Suspects: load or I/O starvation, or Windows throttling while the test windows take focus. Mitigation taken: the test scripts run below normal priority. To collect next time: the status line, Problems and Log when it stops, the Watchlist's cycle counter and the session's in-flight state; if it is a stall rather than slowness, reproduce with the client at Continuous and a parallel run_all | this repository | - | research |
| CD-1 | The Compare dock stays as it is, unused so far, and may be removed later (owner, 17 November 2026). Dragging from its tree onto the main Watchlist is left alone, since it is the same connection and harmless | this repository | - | planned: removal only if still unused |
| TJ-1 | The Trend's header jump, reported by the owner on 15 November 2026 and again after the first fix: the controls moved as the recording tag's words and visibility changed. Fixes merged: the Plot's header folds at once and unfolds only on a width change ([UX #140](https://github.com/shpegun60/telemetry-ux/pull/140), [client #72](https://github.com/shpegun60/telemetry-qt-client/pull/72)), the recording tag no longer wobbles ([client #74](https://github.com/shpegun60/telemetry-qt-client/pull/74)), and the tag's words are Recording, Reads not saved or Partial with the counts in the tooltip ([client #76](https://github.com/shpegun60/telemetry-qt-client/pull/76)). Whether the jump is gone is to be confirmed by the owner; if not, a check that records a live run at Continuous for 10 s and samples every header control's position every 100 ms comes first | UX, this repository | TR-2 | built, to be confirmed by the owner |
| LG-1 | The Log says what happened, to what. The owner's screenshot, 20 November 2026 (32.png): "Command pending" and "Executed" alternate with no Command named, two lines for every run; the start-up warning lists every watched path, one per line, in one event; and when they resolve the Log says "Resolved: measure/Voltage: waiting for a device..." - the old warning's first line, which reads as if Voltage still waited. Found in the code: Main.qml logs device.writeOutcome / commandOutcome / serviceOutcome as bare words under the source "Write", "Command" or "Service", and decides error or info by a regular expression on that text; ProblemsModel::remove logs "Resolved: " plus the whole problem text (EventLog.cpp:329). Wanted: each line names its target and its result in one line ("device/Reset - executed", "device/Config written", "Scale(2, 3) -> 6", "Refused: device/Config - the device does not take this value"); a pending state is not logged unless the operation outlasts the progress threshold; severity comes from the outcome's kind, not its words; a grouped warning is one summary line ("8 watched values wait for a device") with the list in its detail, and its resolution says what changed ("All 8 found on Emulated device"). A design pass with qt-ui-design first, then one slice | UX EventLog, this repository | WL-9 | planned |
| DV-1 | The Viewer's Descriptor view in the new shape. The owner's screenshot, 21 November 2026 (34.png): descriptor.bin opened in the Viewer still shows the old Fields / Commands / Services level and no type names. It follows the Device tree of the named-types plan (sections 14-16): one tree of groups at any depth, subgroups first, the kinds filter, type names "scope::name" with the scope muted, the path grammar group/.../endpoint.member[i], find by name, path or type; the summary line keeps its counts and fingerprint. The owner, the same day (40.png, values.bin open: "70 Fields in 3 groups", flat groups measure / device / signals): every viewer of the device's files that shows the model is reviewed for the new tree, because Fields, Commands and Services no longer split at the top and groups nest - the Descriptor view, the Values view (groups at any depth with their values, Start / Every / Hold kept), and any other viewer that lists endpoints or paths (read-many.bin, batch.bin, identity.bin and session.bin to be checked). Preferably one shared tree component with the Device tree, so the look, the kinds, the path grammar, the type names and find are the same everywhere. After the Device tree's part B | UX device files Viewer | part B of the Device tree | planned |
| PL-1 | Paths cut with room to spare. The owner's screenshot, 21 November 2026 (35.png): in the Batch, item 3 reads "measure/P...r" while the Item column has hundreds of pixels free and the longer "measure/Current" above it is whole. Two faults: the shared path label of UX #154 (part A) does not take the room it has - most likely a width measured once, or against the row's hover buttons, and not measured again when the column or the row changes; and it cut inside the leaf ("P...r"), which section 14.3 of the named-types plan forbids (drop whole segments, the leaf stays whole). One qml_layout check: every path label in the Batch, the Watchlist, Details and the Log shows its whole path whenever it fits, after a resize both ways, hovered and not; when it does not fit, only whole segments drop. Second pair of screenshots (36.png, 37.png): with Details beside the Batch, the hovered item 2 reads ".../SetEnabled enabled=false" while item 3 keeps "control/Scale" but cuts its arguments ("value=0 facto..."); with Details below, every row is whole. So (a) the row's hover buttons (... and x) take their width only while hovered, and the path jumps between "control/" and ".../" as the pointer moves - their room must be reserved or overlaid, never taken from the text on hover; (b) the give-way order is wrong: an item's arguments are secondary and give way before any segment of its path, which names the item | UX path label, BatchPanel | DT part A (UX #154) | planned |
| EM-1 | A richer emulated device, to try every case and watch the graphs. The owner, 21 November 2026 (39.png, the tree today: measure, device, signals): "in one of the runs the tree was much nicer, with lots of different fields, parameters, harmonics... maybe make the emulated device more complex, so different cases can be tested and graphs watched?" The demo device gains, beside its existing paths, which stay exactly as they are (saved projects use them): a nested branch in the group-tree form - for example power/metrology/harmonics/phaseA..C with H1..H50, a Spectrum struct with Bins f32[64], per-phase Voltage, Current, Power and THD; every scalar type (u8..u64, i8..i64, f32, f64, bool); named enums including negative codes; structs nested three deep, an array of structs, a struct holding an array; read-only beside writable values; Commands with and without arguments, a Service that returns a struct and one that takes long enough to show progress, one that fails; a refused write; one branch at the depth ceiling, one name near the 64-byte ceiling, a single-child chain (to see joined rows), groups holding Fields, Commands and Services side by side; and signals made for the Plot and the Trend - sines at several frequencies, a waveform rich in harmonics, noise, step, ramp, saw, bursts, slow drift, different update rates. Possibly a size choice in the emulator's window (small / large, about 1,000 Fields) for scale tests. A design pass first: the architect for the model's coverage, the designer with dataviz for the signals worth plotting; then one slice | Client demo-device | DT part B (group tree in the client) | planned |
| NT-1 | Every window on the new tree, styled for navigation. The owner, 21 November 2026: "this must be styled really well later, so the user navigates as conveniently as possible - and go through all the windows to see whether the logic has stayed old, under the old tree". Two passes after the Device tree's part B. (1) An audit of every window and code path for old-tree assumptions - the flat "group.name" key and the "." separator, a Fields / Commands / Services level, groups per family, one-level groups, paths without type names: the Device tree, the Watchlist, the Batch, Details, the Plot's and the Trend's legends and lanes, the Viewer's files (DV-1), the Log and Problems (LG-1), the command palette, Compare, menus and tooltips, Copy, project files and their reopening, drag and drop (plan section 16), completion (WL-10); each finding listed with its place in the code and fixed or planned. (2) A styling and navigation pass with the designer and qt-ui-design across the same windows: one tree component and one path label everywhere, consistent kinds, type names and counts, keyboard paths between windows (reveal in the Device tree, open in Details, add to the Watchlist, Plot, Batch), breadcrumbs and the context line, and a check per window. The owner, the same day, adds two musts: (a) everywhere it is plain what a thing is - a Command, a Service, a Field or a group (folder) - by the same kind glyph and the same kind word in its tooltip and accessible name, in every window, list and menu, styled as one family; (b) a path can be copied anywhere and pasted anywhere: "Copy path" on every row that names an endpoint or group (the Device tree, the Watchlist, the Batch, Details, the Plot's legend, the Viewer, the Log), and pasting a path into the Watchlist's or the Batch's "+" adds that item at once (WL-10); plus "Copy as code" with the forms the SDK accepts for that path - the device (`telemetry::read<model, "adc/Config">()`, `telemetry::endpoint<model, "adc/Config">`), the Static client (C++ `device.read<"adc/Config">(...)`, `device.adc.Config`; TS `device.read('adc/Config')`) and the Dynamic client (`client.endpoint("adc/Config")`) - each form chosen by the endpoint's kind (read/write for a Field, call for a Command or Service). And, the owner asks, perhaps the Device tree shows the indices: the designer decides how - recommended an optional ID column, off by default and switched on from the header's menu, with "1:0" (group:entry) on an endpoint row and the group's number on a group row; the ID always in the row's tooltip and in Details; "Copy ID" beside "Copy path"; the Viewer's Descriptor and Values views the same. The owner, 21 November: the ID must stay visible somewhere even after `makeId` leaves the SDK's API, "because a user may not want to pull in the whole telemetry library and will implement reading a few parameters by hand". So the ID is always in the row's tooltip and in Details, as "1:0" and as the packed hex the wire carries (0x00010000), with the descriptor fingerprint it is valid for (IDs change when the model changes); "Copy ID" copies both; and "Copy as request" copies the hex bytes of a read (or write, call) request for that endpoint, for someone writing a client by hand. The owner, 23 November: "standardise the tree and everything so it is alike in the Batch, Details and so on - everything user friendly": one tree component (rows, kinds, guides, type names, path label, keys, menu) for the Device tree, Details' trees, the Batch's items, the Watchlist's Tree and the Viewer | UX and client, every window | DT part B, DV-1, WL-10, LG-1 | planned |
| API-1 | One way to address things, as convenient as possible everywhere. The owner, 21 November 2026, on the async example's `client.read(api::device::fields::Config, [](const auto& result) {...})`: "could this be done by paths too? We need to think now so that it is as convenient as possible everywhere." The SDK already accepts paths and handles on every side (named-types slices 1b-3: the device's `telemetry::read<model, "adc/Config">()` and `telemetry::endpoint<model, "...">`, the Static C++ `device.read<"adc/Config">(cb)` and `device_api::client::endpoint<"...">(device)`, TS `device.read('adc/Config')`, the Dynamic `client.endpoint("adc/Config")`), but the examples and docs still lead with the per-family symbols. An architect's pass, then one SDK slice: (1) one primary form everywhere - the path and the handle - with the examples (async_client, nucleo, group_tree, codegen) and the user docs leading with it and the old forms kept as compatibility; (2) async ergonomics on top of the callback core, which stays for the MCU (fixed storage, no heap): C++20 coroutines on hosts (`auto v = co_await device.read<"adc/Config">();`, like TS await) and a blocking wrapper for scripts and tests that pumps process() until the reply or a timeout, never for a GUI; (3) a table in the docs showing the same operation on the device, the Static C++, TS/JS and the Dynamic client, and a parity check that keeps them alike. Owner decision, the same day: "no device uses our SDK yet, so I am tied to nothing" - remove the old forms and keep one way: the flat `Model{fields, commands, services}`, `makeId<g, e>` in the public API (PackedId stays inside the SDK and on the wire) and the per-family generated symbols (`api::device::fields::Config`) go; the group tree, paths and handles are the only way to author and to address, the same on the device, the Static and the Dynamic client. Our examples, tests, the NUCLEO demo, the emulator, UX and the client move in the same change. Clients keep reading v3.0 descriptors. Not removed: the protocol's own description of IDs and values (WireV3.md: PackedId group|entry, the value encoding, the request and reply frames), which a hand-written client needs; add a short "reading a Field without the SDK" walkthrough with one request and one reply in hex, the ID taken from the client's Details | SDK, UX, client | named types slices 1-3 | planned |
| BA-5 | A Batch longer than the device takes at once. The owner, 23 November 2026: "a Batch with more elements - what is 32 anyway - just split it into several transfers". The Batch holds as many items as the owner adds and runs them as consecutive transfers of at most the device's own limit (batch.bin capability; "the Batch holds 32 items at most", DynamicBatch.cpp:578), with progress per transfer and the boundaries visible, since values from different transfers are not read at the same instant. The architect checks where the limit comes from and whether one transfer is atomic on the device, and what a refusal in transfer 2 of 3 means for the rest; the designer shows the boundaries and the progress | UX DynamicBatch, BatchPanel | WL-10b | planned |
| DD-2 | Dropping a group into the Batch brings everything under it. The owner, 23 November 2026: "when I drag into the Batch not everything comes - everything the path holds, Fields, Commands and Services, must come; and the same everywhere, the Watchlist only Fields". This overrides plan section 16, where Commands and Services entered the Batch only one by one, for safety: a group dragged to read its values would silently bring Reset or Calibrate, and Execute Batch would run them. Owner decision, the same day: no switched-off state - "let everything move in; then the user just clicks the crosses on what he does not need". So the Batch takes every Field, Command and Service under the dropped path, recursively, all enabled; the Watchlist and the Plot keep Fields only. What stays as a guard against an unnoticed Reset: the drop badge shows the counts by kind before release ("12 reads - 2 commands - 1 service"), Command and Service rows carry their kind glyph and verb, and one Undo takes the whole drop back | UX drag and drop, BatchPanel | DT part B | planned |
| DD-1 | Drag and drop animated. The owner, 23 November 2026: "drag animation?". With the designer and qt-ui-design (motion that explains): the dragged items lift from the source, the target shows where they will land and the count, they settle into place on drop, and a refusal springs back; short durations, render-thread animators, and none when the system asks for reduced motion | UX drag and drop | DD-2 | planned |
| TR-3 | Trend over long ranges without lifting the archive (the architect's design, 14 November 2026). The owner's rule: looking at now is never thinned - a curve draws raw points while its rows in view are at most 2x the plot's width in device pixels, first/min/max/last per pixel above that (with hysteresis while following), the cursor's value always from raw rows. Following a recording reads only rows after the last one (incremental, one reader connection per database). Long ranges read rollups the recorder writes in the same transaction (1 min, 1 h; 1 s for Fields faster than 1 Hz): additive tables marked complete per run, no version bump. Bounds: 1024 buckets and 4096 points a curve, 200k rows a pan or zoom, stale queries cancelled; a 7-day synthetic recording measured before claiming it is fast The owner, 14 November 2026, later the same day: no long-term analysis for now - the program shows simple graphs of the time it has been running; long periods, archive thinning and Grafana are put off. | this repository | TR-2 | deferred |
| TR-4 | Every run on one time axis. The owner, 17 November 2026: "why not a button - not only All for the current recording but All over all recordings?", instead of looking for a value run by run. Beside All, an "All runs" span shows the plotted values of every recorded run in the project one after another on the Time of day axis (From run start has no meaning there); the time between two runs is a band, "No recording 20:36-22:14", with each run's start labelled; the whole stretch is read as envelopes first, as All reads one run, and in detail as the view zooms in; Measure, the cursor, the pins and CSV work across it. "From another run..." in + Value stays for laying one run over another. This is the long history put off on 14 November (GF-1): it reads several runs and joins them on one axis | Client, recording; UX TracePlot | TR-2 | planned (the owner chose to record it on 17 November and take it later) |
| RT-1 | Thinning the archive itself, as a project's choice. The owner, 14 November 2026: "yes, chosen in the project". Off by default; when turned on, raw samples are kept for the last N days (N the owner's) and older ones only as their per-minute min/max/last/count. A maintenance pass does it, never the recorder's writer thread; a thinned file bumps the recording version so an older Client refuses it rather than showing silent holes; the exact old values are gone for good, which the setting says before it runs The owner, 14 November 2026, later the same day: no long-term analysis for now - the program shows simple graphs of the time it has been running; long periods, archive thinning and Grafana are put off. | this repository | TR-3 | deferred |
| GF-1 | Long-period trends in Grafana. The owner, 14 November 2026: Trend is built last, "together with Grafana"; the live Plot (LP-1) comes before it. Recorded samples are exact little-endian bytes in SQLite, which Grafana cannot decode in SQL, so the options are a plotted numeric column (or view) beside the raw bytes, read through a SQLite data source, or the recording also written to a time-series store (InfluxDB, TimescaleDB, Prometheus) that Grafana reads natively - with what that leaves of the Client's own Trend (recent minutes and hours only, or nothing). Order agreed the same day: fix 8, WL-2, WL-3, WL-4, LP-1, PV-2, then TR-2, TR-3, RT-1 with this. The architect compares the options when it is reached; the owner chooses The owner, 14 November 2026, later the same day: no long-term analysis for now - the program shows simple graphs of the time it has been running; long periods, archive thinning and Grafana are put off. | Client, recording | LP-1 | deferred |
| PV-2 | Device-tree previews read in groups, not Field by Field. The owner, 14 November 2026: "can't everything be read in bulk, by group, rather than per Field?" Today a preview is one FieldRead at a time, at most one pending and 500 ms apart, so a group of 30 Fields in view takes 15 s to fill. Instead: the scalar Fields in view (a group expanded, the rows on screen) go out as one ReadMany of up to 32 per request, bounded by the device's request and reply limits; structs and arrays, which ReadMany does not take, go as one Batch of FieldReads where the device offers Batch, and one at a time only where it offers neither. The refresh age, the one-request-in-flight rule and the priority of Watch and of the user's own reads stay as they are. A Field the Watchlist already reads shows the Watchlist's value and is not read again. S3-A's struct members ride on the same read: one read of the struct fills every member. The owner, later the same day: "or remove polling from the main tree altogether - or poll the open Fields as a group, not one after another but all at once, once a second or less?" So: every Field in view goes out in the same cycle and its values land together, one snapshot, refreshed every 1 s or slower (not one Field each 500 ms); still last in priority after the user's reads, Watch and Batch, and still off by default (family spec A1). Taking previews out entirely stays the alternative - the Watchlist is the live view and Details reads a Field when it is chosen. **Planned with the designer and the architect (14 November 2026)**: both keep previews, off by default, read as one snapshot - every Field in view in the same cycle, by ReadMany portions of up to 32 (Batch for structs and arrays, FieldRead one by one only without either), one request in flight and only when the session is idle - the owner: "the priority of these requests is even lower than the Watchlist's", so the user's reads, the Watchlist, Batch and writes always go first and a Watchlist that polls continuously leaves the tree's last values standing, marked stale - the results drawn together when the last portion lands, cycles never overlapping. A Field the Watchlist reads takes the Watchlist's latest value in each snapshot. The tree's "Preview values" box becomes a "Values: off" button beside Find: Off, Every 1 s, Every 2 s (chosen when turned on), Every 5 s, Read now (F5), saved with the project; a changed value is marked until the next snapshot; stale after 3 intervals. Other debuggers keep their browsing views as one picture too (Keil's periodic window update, IAR's Live Watch beside Watch, CubeIDE's SFRs only when stopped). Before PV-2a, as its first step (the owner, 14 November 2026: "check the protocol models we have - maybe they could be improved, or is it already optimal"): a review of the protocol model with the architect and measurements on the demo device over TCP and the serial link - per-request and per-item cost of FieldRead, ReadMany and Batch, whether a member or array-slice form of ReadMany would beat Batch of FieldReads for structs, one Batch for a mixed set against ReadMany plus Batch, and a "changed since" or device-pushed form against polling - written up in the SDK with a recommendation; any protocol change becomes an SDK slice of its own, for the owner to decide. Slices: PV-2a the read-size budgets shared with the Watchlist (ReadPortions.hpp), PV-2b the cycle in EndpointPreviews, PV-2c the interval and the button, PV-2d the Client (pin, interval saved, request counts). **Built 15 November 2026**: the protocol review is ReadCost.md in the SDK (#59, #60) and the Watchlist's measurements in [WATCHLIST_SCALE.md](WATCHLIST_SCALE.md); PV-2a is `ReadPortions` (telemetry-ux #95); PV-2b and PV-2c are telemetry-ux [#96](https://github.com/shpegun60/telemetry-ux/pull/96) - one snapshot a cycle by ReadMany and Batch, landing together, 2 s by default, "Values: off" with Every 1 s, 2 s, 5 s and Read now (no F5: the Client's F5 reads all now); PV-2d: the project keeps the values and their interval. A Field the Watchlist reads is not read again: its value comes from the Watchlist as it arrives. Left: the changed-value mark until the next snapshot, and that value landing with the snapshot rather than on its own | UX | — | done |
| S3-B | Device snapshot time and validity in Trend and statuses | UX | S3-A | dropped: the owner, 14 November 2026, wants no device time - each Watchlist read is stamped when the PC receives its reply, as it already is |
| S3-D | Record the Watchlist to CSV with device time, validity and status; export the Trend; copy a table | UX | S3-B | planned |
| S3-E | Trend v2: several series, colours, legend with live values, pause, cursor, statistics, fixed axes and window. The owner asked again on 11 November 2026 for several Fields at once; the designer is designing the series choice, axes and legend | UX, this repository | S3-B | partial: the client has one historical series with zoom/pan, exact cursor and Follow; multiple series, richer legend, statistics and fixed-axis controls remain |
| S4-B | The Watchlist survives a lost connection | UX | B1–B5 | done by WL-4c: the Watchlist keeps its rows across a disconnect and reads them again on reconnect |
| S4-D | Units, time, decimals and a "confirm" flag for Commands from presentation metadata, Qt and web | SDK, UX | S3-B | schema-bound labels/units/ranges/steps exist in Qt and web; full time/precision/confirmation contract remains |
| S4-E | Disabled styling, Tab order, menu checkmarks | UX | — | partial: current controls, palette focus and checkmarks tested; full accessibility qualification remains |
| S4-F | Plain wording, one string table, developer view for protocol terms | UX | S4-E | planned |
| S4-G | Measure / Files / Diagnose views (Ctrl+1..3), independent saved layouts and Reset perspective | this repository | — | implemented over the existing static docks; native failure and separate-process restart checks pass ([implementation boundary](WINDOW_LAYOUT.md#how-the-popular-programs-are-built-architect-12-november-2026)) |
| S4-H | Watch as a table: Name, Value, Unit, Age, Status; min/max/mean; limits; sorting, selection, Delete, Ctrl+C | UX [#52](https://github.com/shpegun60/telemetry-ux/pull/52) | S4-D | partial: Name/Value/Status rows and inline writes; full table/columns/statistics remain |
| S4-I | Workspace file: connections, watched paths, interval, Trend series, layout; never connects or polls by itself | this repository | S1-C, S4-B | planned (to be taken in by PF-1, the project as a file) |
| P-1 | [Projects](PROJECTS.md): explicit New/Open folder, all working files under it, Project and Device sections, checked local file actions, name settings, asynchronous imports and saved watch bindings/documents/layouts. Opening never reconnects or resumes polling/mutations. The 13 November direction supersedes the earlier beside-program/app-data fallback. A display alias may differ from the folder name; device names remain independent | This repository; optional DeviceFilesPanel header in UX | F-4 | implemented, including project recording and one saved history-series selection; broader multi-series state and retention remain with R-1/S3-E |
| S4-J | Direct manipulation: drag onto Watch or Trend, right-click menus, Ctrl+K, shortcuts | UX [#53](https://github.com/shpegun60/telemetry-ux/pull/53) | S4-H | tree menus/search/keyboard implemented; drag and drop remains |
| L-2 | The window's room: every panel looked at for space spent on frames rather than content - a dock's title repeated inside it (Trend's "TREND", the Device tree's "DEVICE ENDPOINTS"), rows of tabs stacked over the Viewer (the dock's title, the dock's tabs, the files' tabs), empty states that fill half a panel (Details' "Select a Field") - and a budget of rows per panel. The owner, 12 November 2026: "we are adding many functions; think about using the room well". And, the same day: look at how the window is laid out as a whole, against the popular IDEs - Eclipse, Qt Creator, Visual Studio Code, Visual Studio, the JetBrains IDEs - where the files are open in the centre - an editor area - while here a Viewer dock shows them beside the other docks; take what fits, but keep that anything can still be docked in the centre; and the two layers of tabs in the centre today (the dock group's Watchlist / Viewer, then the files' own tabs) are to go or be explained. First the designers' audit and comparison from screenshots of the real window and of those programs, with options for the owner, then the changes, with T-1's Compact density. Later the same day the owner made it the work of now: "everything takes the whole screen and it is all inefficient", and the windows are to look professional, done with the designer and the skills (`qt-ui-design`). The designer is to look at Eclipse and the other IDEs themselves, through their own documentation and screenshots, not from memory: Eclipse's workbench (views, the editor area, perspectives, minimised stacks), Qt Creator's modes and panes, VS Code's side bars, editor groups and panel, Visual Studio's tool windows and auto-hide, the JetBrains New UI and its compact mode. Eclipse's perspectives are to be weighed against S4-G's Measure / Configure / Developer views | UX, this repository | H-2a | now. The designer's audit is done and recorded in [WINDOW_LAYOUT.md](WINDOW_LAYOUT.md): where the room goes, in pixels, the IDEs compared from their own documentation, three layouts, the density's numbers, the order of work. The owner chose **layout A**, a workbench with an editor area, on 12 November 2026 ("let's try it this way, but work more with the designers"). The work goes in WINDOW_LAYOUT.md's order: frames off, density, the tree's watch boxes, the workbench, then the views. The designer looks at real-window screenshots after each visible step |
| T-1 | The Device tree compact, a Compact density for the window, and watch boxes on groups ([design below](#the-tree-density-and-trend-designer-11-november-2026)) | UX, this repository | the device-files slices | implemented: compact scale, group watch boxes and Undo; the later accepted compact default plus zoom supersedes the two-density proposal |
| R-1 | Recording what the Watchlist reads into a time-series store on this computer, with the PC's time, for Grafana and for Trend's history ([below](#recording-the-watchlist-the-owner-11-november-2026)) | This repository; SQLite stays outside portable SDK/UX | S3-D, I-1 | partial: exact bounded Watch recording to project SQLite, drain/flush and offline Trend are implemented; Grafana, export and retention policy remain |
| S6-A | Parameter set: snapshot the writable Fields to a file; compare the device against it | UX | B1–B5, S1-C | planned |
| S6-B | Apply chosen differences with readback; "live, not committed" marker; Commit as its own confirmed step | UX, SDK convention | S6-A | planned |
| S6-C | Configure table (Device, New, State; Apply selected, Revert, Commit) | UX | S6-B, S4-G | planned |
| S7-A | Command-line tool `list/read/write/call/watch --csv` with JSON output; a Python package later | SDK | S1-A | planned |
| S7-B | Device-side access levels | SDK | a device that serves writes | later |
| W6 | The old web page's handling of connection attempts and retirement folded into `examples/web_device_starter`, Dynamic only | UX | B1–B5 | planned |
| C2-2 | Links and framings in the SDK: `Link`, `Framer`, `LinkTransport`; `TcpTransport` rebuilt from them with no change in behaviour, proved by an equivalence trace | SDK | C2 | implemented; generic Session entry point and Serial decomposition remain separate steps ([plan](CONNECTION_METHODS.md#step-2-in-detail-links-and-framings-in-the-sdk)) |
| A-1 | Accessibility of the connection UI: every link reachable from the keyboard, names for screen readers, contrast to WCAG, the interrupted-request state led by the main button | this repository | C2 | merged ([#3](https://github.com/shpegun60/telemetry-qt-client/pull/3)) |
| DS-1 | Design system in the library: a `Theme` singleton of colour roles and host-overridable `Type` scale | UX | — | implemented; later compact/zoom decision supersedes the original 16 px default |
| DS-2 | The program adopts the shared colour/type scale, compact rows, zoom and `qsTr` with a check that fails on an unwrapped visible string | this repository | DS-1 | implemented; QML module extraction is DS-2c |
| DS-2c | The rest of the window's structure: the docks out of `Main.qml`; the program's QML built as a `qt_add_qml_module` (STATIC, no plugin) with every file in it - `connection/Format.js` and `TelemetryControls` included - so qmlcachegen compiles it, qmllint checks unqualified access and the components take typed properties | this repository | DS-2 | planned |
| DS-3 | The panels adopt it: shared roles, status colours as roles (a value is data, not status), the system fixed font for values, one row height, `framed: false` for docked panels, `qsTr` | UX | DS-1 | adopted by current panels; not a claim that every custom style or accessibility path is qualified |
| DS-4 | The `TelemetryDark` style moves into the library, since the panels only look right with it | UX | DS-3 | planned |
| E-1 | The emulated device's model moves into the SDK as the shared example device, behind a store interface, with its windowless executable; the program keeps the built-in one. It is the base of a WebAssembly device for a browser later | SDK, this repository | S1-A | planned |
| F-1 | Read-only file access after discovery: List, Stat and Read in pieces through the client's one queue, with progress and cancel; the framer switches the reply it expects at a frame boundary | SDK | C2-2 | implemented ([contract](DEVICE_FILES.md#the-sdk-plan-architect-11-november-2026)) |
| F-2 | The Device files panel and the optional dock: the files as a tree of their path segments, download one, the selected or all, the text and hex viewers | UX, this repository | F-1, DS-3, DS-2c | core delivered, including viewers/files-only/status/shortcuts; remaining files-only guidance and focus flows are in DEVICE_FILES |
| F-3 | Formats and codecs: the system formats (the descriptor; CSV tables for values, settings and logs) with their viewers; the SDK document "Device file conventions" - which files to create, what goes in them, their names | SDK, UX | F-2 | delivered foundation; richer Descriptor summary/diff and worker parsing remain |
| F-4 | Write (upload), behind "Allow changes" | SDK, UX, this repository | F-3 | implemented; no automatic replay of an uncertain upload/save |
| F-x | The device-files queue in detail: I-1 identity (done, SDK #53), H-1 hex view, V-1 codec views and menus, H-2 editing, F-4, F-5 the conventions document | SDK, UX, this repository | F-2 | in [DEVICE_FILES.md](DEVICE_FILES.md#slices-from-here) |

The link status (rate, round-trip time, timeouts, reconnects, the last error in words,
"not a Telemetry device") joins the header with the error kinds of C2.

## The tree, density and Trend (designer, 11 November 2026)

The owner: "the tree is enormous", watch boxes on groups, a button that appears and
moves everything, and Trend with several Fields.

**The tree (T-1).**
- **Rows:** on `Type.rowHeight`, not a fixed 38 px. Indent 16 px; a 16 px watch box with a 24 px hit area.
- **Removed:**
  - the `DEVICE ENDPOINTS` heading, which repeats the dock's title;
  - the permanent footer note. Its idea moves into Details' empty state for a Command or Service.
- **Search:** the `Clear` button becomes a ✕ inside the field, with the placeholder `Find by name (Ctrl+K)`.

**Density (T-1).** View → Density: Comfortable (the default) or Compact, remembered.
- Compact moves the whole type scale one step down through `Type`.
- Body text goes from 16 px to about 14 px, rows from 32 px to 24 px, controls from 32 px to 28 px.

**Watch boxes (T-1).** Ticking a box means the Field is watched, at once. There are no marks and no `Add N` button, so nothing appears and nothing moves.
- **A group's box has three states:** all its Fields watched, some, or none.
  - Partial or empty → watch all; ticked → stop watching all.
  - Space does the same on the current row.
- **No confirmation:** a group change shows `Watching 500 Fields from signals. Undo` in a status line kept at the bottom of the tree, always reserved, blank when idle.
- **The 1024-Field limit** is said in the same line.
- **While polling,** the boxes are off with `Stop polling to change the Watchlist.` until the provider can change the list between cycles.
- `Watch this group` in the context menu flips between `Watch all in group` and `Stop watching group`.

**Trend with several Fields (S3-E).**
- **Choosing a series:** the Watchlist row's colour swatch toggles plotting it; Trend has `Add series ▸`.
- **Limit:** at most 8 series.
- **Colours:** new Theme roles `series1`-`series8`, the dataviz palette.
  - A colour stays with its Field: removing one series never recolours the others.
  - Status colours are never series colours.
- **Layout:** `Lanes | Overlay`.
  - **Lanes** is the default: one lane and Y axis per series, sharing one time axis, because the descriptor has no units and ranges differ widely.
  - **Overlay** puts every series on one Y axis.
- **Legend:** each entry has a swatch, the name and the latest value; a click hides that series.
- **Crosshair:** one, with a readout of every series.
- **Gaps:** a line breaks across a lost connection and does not bridge it.
- **A table version** under `⋯`.
- **Later:** zoom and pan, Y locks, statistics, export, units.

## Recording the Watchlist (the owner, 11 November 2026)

The owner: what the Watchlist reads could be written to a database, to look at it in Grafana and to show it in Trend. The open question was what happens when the watched Fields change.

**The shape that answers it.** One row per reading: the PC's time when the reading arrived, then the series key and the value.
- **The series key** is the device's identity ID (I-1) and the Field's path, with the descriptor's fingerprint kept beside it.
- **Changing the watched Fields** starts or ends series; nothing is rebuilt.
  - A new Field begins its own series.
  - A Field no longer watched simply stops.
  - What was recorded stays.
- **Grafana and Trend** find a series by device and path.
- **Gaps** show as gaps.
- **The fingerprint** shows when new firmware changed what a Field of the same name means.

**Time.** The PC's time now, as Trend already uses. The device's own time joins it with S3-B.

**One store per device** (the owner): it lives in the device's own folder, `Device files\<name> [<id>]\recordings\`, beside its files.
- It follows the device across connections and renames, as the folder does.
- Trend can pick several recorded series of that device to show, the same choice as for live series (S3-E).
- Grafana reads the same store.

**Open, for the architect when its turn comes:**
- the store: SQLite beside the program, InfluxDB or Prometheus remote write, or a CSV per session first (S3-D);
- where the writer lives: the SDK, so the web client and the command-line tool share it, or UX;
- retention and size.

## How to measure "simpler"

Repeat the same measurements after each stage. The targets are a proposal awaiting
confirmation.

| Measure | 11 Nov 2026 | Proposed target |
| --- | --- | --- |
| From nothing to your device's values in a Qt panel | ~45 min, reading source | under 15 min from the documentation alone |
| Documents a newcomer had to read | ~15 | 1–2 |
| Concepts (device / client) | ~10 / ~8 | clearly fewer, counted the same way |
| User code: server | ~95 lines of glue | 0, a ready server |
| User code: client | ~20 C++ + ~65 QML | ~15 QML, no C++ |
| CMake | 2 packages, 4 components, 3 targets | 1 package, 1 target |
| Actions from launch to the first value in the GUI | 4–6 | 3 or fewer |
| Active controls after connecting | 48 | about half, in the operator's view |

No measurement yet supports the claim that Telemetry is more convenient than other
tools: there are no task times, error counts or user sessions. Other tools cannot speak
Telemetry, so a fair test puts the same data source behind each. The smallest useful
test:

- **People:** 3–5, at least one who did not build Telemetry.
- **Setup:** one fixed build at 1600×900. The emulated device is the source, or a real
  device.
- **Baseline:** the tools the team uses today for the same jobs.
- **Tasks:**
  - find a Field whose name appears in two groups;
  - watch 8 values at 500 ms and stop;
  - change Gain, apply it and confirm the readback;
  - arrange the panels, restart and get the arrangement back;
  - disconnect during a write.
- **Record:** completion, time, errors, requests for help and a 1–5 rating, with "not
  applicable" where a tool lacks the function.

The same tasks also settle whether operators need the generic tree at all, and whether
a web interface earns its cost.

## Decisions still open

1. **QML leads and the web keeps the same contract:** agreed?
2. **The targets** in the measurement table: confirm or change them.
3. **The user test:** who takes part, and when.
4. **What "Modbus" means:** Telemetry carried inside Modbus (a connection method), or a
   device's own register map (a different device model). See
   [CONNECTION_METHODS.md](CONNECTION_METHODS.md#modbus-an-open-question).
5. **A web user:** a separate web client becomes worth building once one is named.
