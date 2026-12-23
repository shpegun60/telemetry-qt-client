# Library sources

These directories are Git submodules, not generated build output:

| Directory | Responsibility |
| --- | --- |
| `telemetry-sdk/` | Headless model, protocol, clients, transports and Qt connection session |
| `telemetry-ux/` | Reusable Qt Quick presentation components |
| `KDDockWidgets/` | The application's docking workspace |
| `COBS/` | Framing on a serial line, for the SDK's serial profile and the client's Serial method |

The client records each exact library revision as a Git submodule entry. SDK
and UX remain separate repositories and reusable libraries. They do not become
part of the client's own implementation. Third-party licenses stay with their
respective sources.

## Open and build

Open the client's root `CMakeLists.txt` in Qt Creator and select its Qt 6.12 kit.
CMake initializes missing required submodules using Git. This first preparation
needs Git and network access. Existing library checkouts are never reset or
checked out by CMake. A client configured with `-DTELEMETRY_CLIENT_SERIAL=OFF`
neither initializes nor compiles COBS.

To prepare everything explicitly before opening the IDE:

```sh
git clone --recurse-submodules https://github.com/shpegun60/telemetry-qt-client.git
```

Or, from an existing client checkout:

```sh
git submodule update --init
```

After pulling a client revision that changes a library pin, consciously update
the submodules with that command. Commit or save any library work first. Do not
use `--force` on a checkout containing work you need to preserve.

## Edit a library

The SDK and UX sources shown in Qt Creator come from these directories. Create
a branch in the relevant library before editing it, for example:

```sh
git -C third-party/telemetry-ux switch -c my-presentation-change
```

Build the same client target to test the change. When ready, commit and push the
library change in its own repository, then commit the updated submodule entry
in the client. The client's Git diff shows a library revision change, rather
than a second copy of its source files.

For an already existing checkout elsewhere, CMake also accepts explicit
`FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK`, `FETCHCONTENT_SOURCE_DIR_TELEMETRYUX` and
`FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS` paths. These overrides leave the recorded
submodules untouched. `COBS_ROOT` supplies an explicit COBS
checkout. Source archives without Git metadata require these source overrides.

Object files, generated QML metadata and executables remain in the selected
`build/` directory. Removing that directory does not remove library sources.
