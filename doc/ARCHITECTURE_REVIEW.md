# Architecture review: three repositories (2026-11-11)

A record of the review that split Telemetry into three repositories. File names and
paths are those of the workspace the review was made in; what it decided is in effect
in this repository and in the [roadmap](ROADMAP.md).

Read-only review of `telemetry-sdk`, `telemetry-ux` and the client folders after
the owner's decisions of 2026-11-11 (three repositories; the GUI uses the Dynamic
client only; Static and Dynamic SDK clients symmetric in essence). Verified in the
code where a file is named; the rest is the reviewer's inference.

## Verdict

The split is right and the dependency direction is mostly clean: the UX library
includes only public SDK headers and JS exports, and the SDK has no GUI Qt. Three
things are wrong: (a) edges from the SDK back to the UX (the codegen extension, a
Python meta-package cycle, CI checkouts, README links) — slice B5 removes them;
(b) two applications still live in the UX (the Inspector, the docking example),
both duplicating the new client; (c) the exact version pins have drifted, so the
repositories are not tested against each other's current code.

## Findings

1. **`integration/qt` stays in the SDK** (Qt Core/Network/SerialPort only). Name it
   as the Dynamic host session; move `DescriptorBootstrap` (its only Qt use is
   `QByteArray`) to a Qt-free module (A4/G6).
2. **The Dynamic "PC profile" already exists**: `HostWorkbench`, `SnapshotStore`
   owned copies, `RequestEditor`. Promote and rename `integration/{inspector,
   workbench}` as the Dynamic convenience layer instead of building A6–A8 as a
   second layer beside it.
3. **Applications in the UX.** `examples/inspector` (its own TCP demo server and
   peer, a UART mode, Windows packaging and workflow) and `examples/qt_docking`
   (KDDockWidgets, GPL, in an MIT repository). Retire the Inspector once the client
   covers TCP (and serial if wanted); move Windows packaging to the program
   repository; delete `qt_docking`, which the client continues.
4. **Six copies of host device-server glue** (UX `TcpDemoServer`/`DemoPeer`, two web
   example peers, the emulator's `DeviceServer`/`WebServer`). S1-A at a larger
   scope: an SDK test-support target with the fault controls, shared by SDK, UX
   and client tests.
5. **B5 is the main source of lock-step releases**: the codegen requires the UX
   codegen package at exactly the SDK version; `packaging/full` and the UX
   `setup.py` require each other; SDK CI checks out the UX; the SDK README links into
   the UX Inspector.
6. **JS split is right** (SDK `web/` headless, UX `web/` DOM). Deprecate the UX
   `WebSocketTransport.js` re-export; its test moves to the SDK.
7. **Presentation metadata** (inferred): units and scale are device semantics and
   the planned SDK CLI needs them. Put the format and a Qt-free parser in the SDK;
   keep labels, help and the overlay in the UX. Decide before S4-D.
8. **Client build wiring**: today the client `add_subdirectory`s whatever sibling
   checkout is present, with forced cache variables. The program repository uses a
   root `CMakeLists.txt` and `cmake/TelemetryDeps.cmake` (FetchContent at release
   tags, `FETCHCONTENT_SOURCE_DIR_*` for local checkouts, `if(NOT TARGET ...)` guards
   so `client/` and `device-emulator/` open alone or together, no forced cache).
9. **Versioning (S5-A)**: independent SemVer per repository with tags and a
   changelog; in 0.x a minor bump is breaking, so `SameMinorVersion` now and
   `SameMajorVersion` from 1.0; consumers write `find_package(Telemetry 0.2)` and
   npm `>=0.2.0 <0.3.0`; the Descriptor/wire version stays separate and decides
   device compatibility. CI: each repository's own suite required; the UX against
   its minimum SDK tag and the latest SDK release (required) and SDK main
   (informational); the client against its pinned tags (required) and both mains
   (informational, nightly, opens an issue); the SDK runs an informational downstream
   build. Then delete `release-pair.*`, all SHA pins and the SDK's UX checkout.
10. **Slice order**: B1 cannot land alone (the UX codegen uses the Static
    configurator): B2+B4 in one pull request, then B1, B3, B5. B1 must flip the UX
    build defaults (Dynamic and the SDK become required). Among the A slices, A3
    (link the generated client for Cortex-M7) first; A2 only after the downstream
    CI exists; D1 (bind by path) before S1-C. Move C1 up: **minimal S5-A, then C1,
    then B, then A.**
11. **Documents**: `TELEMETRY_DIRECTION.md` still says "stop keeping the client as a
    separate product", against S1-E and C1; S2-B, S3-A, S4-B and S6-A still depend on
    the struck S2-A; the S0-C status is stale. `WINDOW_DESIGN.md` builds the emulator
    by default and offers *Start the demo device*, while C1 says it is not shipped —
    the owner chooses. The client's web page and the emulator's `WebServer` belong
    with the UX `web_device_starter`, not in the program repository.

## Placement, in short

- **SDK**: delete `doc/evidence` (121 files, 6 MB; keep evidence as CI artefacts,
  with the CI steps that verify it), `packaging/full` and the UX generator
  documents (B5); fold `lib/client/web` into `web/`; move `SdkUxRoadmap.md` and
  `HostApiRoadmap.md` to the program repository; rename `examples/structured_client`
  and `tests/dynamic_client_review`; later consolidate the read_many, rpc and
  codegen examples.
- **UX**: delete `release-pair.*`, the Python codegen package (B4),
  `tests/{codegen_qml,static_qml_configurator,web_starter}` (B1–B3), `doc/evidence`,
  `examples/{codegen_qml,qt_docking}`, later `examples/inspector` with its tests;
  move `packaging/windows` and `windows-portable.yml` to the program repository;
  merge `examples/dynamic_qml` and `qt_connection` into one starter; rewrite the
  README to start from the library.
- **Program repository**: the client (`App.*`, `main.cpp`, QML, `TelemetryDark/`,
  checks, tests, `WINDOW_DESIGN.md`) and the emulator (`Device.*`, `ConfigStore.*`,
  `DeviceServer.*` until S1-A, `main.cpp`, its tests) move; `CMakeLists.txt`,
  `RunPair.ps1`, `check_pair.py` (sibling-path and SHA assumptions), `CHECKS.md` and
  `TELEMETRY-LOCALHOST.md` (the new README) move with edits. Not carried over: the
  direction and market documents as they are (links into projects outside these
  repositories — a cleaned roadmap instead), `experiments/kddock_workspace` and
  `ads_workspace` (machine paths), the web page and `WebServer`, `.build/`.

## Inside each repository

One concept has two homes (the SDK's Python package under `tools/` vs the UX's
under `python/`; the SDK's JS in both `lib/client/web` and `web/`); one name means
different things across repositories (`inspector`, `structured_client`,
`qt_connection`); "encoded" lives in three places in the SDK; 27 qmake `.pri`
files sit beside CMake. Test suites named after a concern (structured,
ergonomics, regression, scalability) cannot be found from a module: add a
module-to-suite table in each `tests/README`. "Start here": the SDK README opens
with the JS session and its documents are mostly Ukrainian; the UX README opens
with an application; the program repository's "open in Qt Creator and Run" is the
right model.

Target layouts: SDK — `lib/{telemetry,client,wire,resource,common,integration,
<vendored>}`, `web/` (all JS), `python/telemetry_codegen`, `tools/`,
`examples/{device,client,host,web,codegen,boards}`, `tests/`, `doc/{user,reference}`.
UX — `lib/qml/Telemetry/UX`, `web/`, `examples/{qml_start,web_session,
web_device_starter,web_structured}`, `tests/`, `tools/`, `doc/`. Program —
superbuild `CMakeLists.txt`, `cmake/TelemetryDeps.cmake`, `client/{src,qml,tests}`,
`device-emulator/{src,tests}`, `doc/`, `tools/`, `packaging/windows`, `.github/`.

Mechanical moves, one pull request each, ranked: delete the evidence and review
receipts with their CI steps; rewrite both READMEs around one "start here"; fold
the SDK's `lib/client/web` into `web/`; delete `qt_docking` and move the Windows
packaging (with C1); rename colliding names at the 0.2 bump with CMake aliases;
move the SDK's Python package to `python/`; translate the SDK documents gradually.

## The owner's decisions on the open points (2026-11-11)

- **One project, the demo device built into the client** (revised the same day):
  the user never manages the device. *Demo device* is one of the connection
  targets in the address list; Connect starts it inside the client on a free
  127.0.0.1 port and connects, Disconnect stops it. No additional buttons or
  panels for it anywhere: only the address-list entry and the usual
  Connect/Disconnect. The same
  device code is also built as a small headless target in the same project, used
  only by checks that need the device as a separate process (killing it after a
  Command). One Qt Creator project; no separate emulator program.
  Inside, the project is split into subdirectories, each with its own
  `CMakeLists.txt` added from the root: `app/` (the client, C++ and QML),
  `demo-device/` (a library the client embeds, plus the headless target),
  `tests/` (the client's checks), `cmake/TelemetryDeps.cmake` (the SDK and UX at a
  tag, or from local checkouts), `doc/`, `packaging/windows/`, `.github/`.
- **Both UX programs retire**: delete `examples/qt_docking` now; retire
  `examples/inspector` once the client covers it; the Windows packaging moves to
  the program repository.
- **The client connects over TCP and serial**, using the SDK's Qt serial transport,
  so the Inspector can retire completely.
- **Committed evidence goes**: `doc/evidence` leaves both repositories with the CI
  steps that verify it; evidence stays as CI artefacts.

## Slice order adopted

1. **S5-A minimal** — independent SemVer, `SameMinorVersion`, `find_package(... 0.2)`,
   no SHA pins in the client.
2. **C1** — the program repository (client + emulator, superbuild, FetchContent at
   tags with local overrides), with the Windows packaging; delete UX `qt_docking`.
3. **Evidence** — delete committed evidence and its CI steps (one pull request per
   repository).
4. **B2+B4**, then **B1** (flip the UX defaults), **B3**, **B5**.
5. **Client serial**, then retire the UX Inspector.
6. **A3**, then A1, A2 (after downstream CI), A4, A5; D1 (bind by path) before
   S1-C; the Dynamic convenience layer built on the existing Workbench rather than
   a second layer.
