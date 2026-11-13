# Projects

A project is a folder containing the Client's working files and saved workspace.
Create or open one before opening a file in the Viewer or making a working copy
of a device file. Connecting to a device, inspecting its tree and reading Fields
do not require a project.

## Start and reopen

1. Choose **File > New project…** (`Ctrl+Alt+N`) and choose a folder. The folder
   may already contain user files; New refuses an existing Telemetry project
   rather than replacing its metadata.
2. Use the **Project** section in the Files dock to browse local files. The
   **Device** section lists the connected device's files independently. Opening
   a project never connects a device.
3. **File > Open file…** (`Ctrl+O`) opens a file already inside the project. A
   file outside it is imported into `imports/`, and the Viewer opens that copy.
   The external original is not edited.
4. Choose **File > Save project state** (`Ctrl+Alt+S`), or close normally, to
   save the workspace. **File > Open project…** (`Ctrl+Alt+O`) reopens its folder.

Without a project, a file operation offers New or Open project and continues
after a successful choice. Cancelling does not create a temporary working
project. A project can also be selected explicitly on the command line:

```powershell
.\telemetry-qt-client.exe --create-project C:\measurements\bench-a
.\telemetry-qt-client.exe --project C:\measurements\bench-a
```

These options are mutually exclusive and do not imply `--connect`.

Project changes wait for imports, transfers, foreground requests and Watchlist
polling to finish. Stop polling first. Unsaved local file edits offer Save,
Discard or Cancel before a switch; Cancel keeps the old project and editors.
An unavailable or locked target does not replace the active project.

## Where things live

```text
bench-a/
  .telemetry/
    project.json           project name and presentation state
    project.lock           held while the project is open
    layout.json            Measure arrangement
    layout.json.files      Files arrangement
    layout.json.diagnose   Diagnose arrangement
    ui.ini                 project zoom and selected perspective
  files/                   space for user files
  imports/                 copies opened from outside the project
  devices/
    <device folder>/       device files, preserving their device paths
      .device-bytes/       reference bytes used by the file editor
```

Conflict copies and import staging also remain inside this project. The normal
working path has no fallback beside the executable, in application data or in an
application-created temporary project. With no project, the default layout is
kept in memory; an explicit `--layout-file` remains a separate host/test option.

The Project tree hides only the root `.telemetry` metadata directory. User
dotfiles and a nested user directory named `.telemetry` remain visible. Directory
enumeration is lazy and follows filesystem changes. Enter opens a file or
expands a directory; the context menu offers Open, Copy path and Show in folder.
The tree itself never renames, deletes or edits files.

Import copies in 64 KiB blocks on one worker thread, reports progress and can be
cancelled. Existing files are not overwritten: another import of the same name
gets a suffix. A failed or cancelled import does not publish a partial final
file. Closing while an import is active requests cancellation and waits for its
completion before continuing the close decision. A copy that was already
published successfully remains a successful import.

**Explicit exports may go elsewhere.** Download/Save as, saving edited bytes as a
copy, and exporting the Log let the user choose an external destination. They
are exports, rather than implicit Viewer working storage. Opening an external
file later imports a project copy again. Save locally and Write to device remain
different operations; see [Device files](DEVICE_FILES.md).

## What is restored

- The project's display name, its Files section proportions, and its workspace
  arrangements and zoom.
- Open local documents and their requested view modes: automatic, decoded,
  table, text or hex. Paths are relative to the project, so moving the whole
  folder does not depend on its former absolute path. Restoring a document reads
  its local copy; it does not download it again. Already-open documents are not
  reloaded, so restoring metadata cannot overwrite their unsaved edits.
- The ordered Watchlist bindings, interval and explicit ReadMany/Individual
  preference. Live samples, a running poll and unfinished operations are not
  saved or resumed.

Watch bindings store the original **group name and endpoint name separately**.
They do not store schema-local numeric Field IDs or translated presentation
labels. For example, group `a.b` plus Field `c` differs from group `a` plus Field
`b.c`. At the next admission each binding is resolved against the current
Descriptor. Missing, ambiguous, unreadable or unsupported Fields are reported
as unresolved rather than rebound to a Field with a coincidentally reused ID.
An interval is 0–60 000 ms; 0 means continuous low-priority polling *when the
user starts it*. A Watchlist holds up to 1 024 scalar Fields and uses the existing
provider's sequential portions; a saved list does not create a new client or FIFO.

Unavailable local documents and unresolved bindings remain saved. Opening the
project offline retains the desired names while waiting for a device; it does
not treat every offline Field as missing. Project settings can forget confirmed
unavailable items explicitly. Forgetting changes saved metadata only; it does
not remove resolved Watchlist rows, close documents, discard drafts or issue a
device request.

The project does not save a connection's credentials, automatically reconnect,
enable mutations, resume file Live mode, or repeat Command/Service/Write work.
Recent connections remain separate presentation state, kept in memory with the
default settings rather than in the project. Restoring watch metadata never
changes the Details selection or applies its draft.

## Format and ownership

`.telemetry/project.json` is a UTF-8 JSON document of at most 1 MiB:

```json
{
  "format": "telemetry-project",
  "version": 1,
  "state": {
    "projectName": "Voltage bench",
    "watchlist": {
      "version": 1,
      "fields": [{"group": "measure", "name": "Voltage"}],
      "intervalMs": 100,
      "mode": "readMany"
    },
    "openFiles": [
      {"path": "imports/capture.bin", "devicePath": "", "viewMode": "hex"}
    ]
  }
}
```

`devicePath` is optional metadata for a local copy of a device file, not a host
filename or permission to write that device. Paths under `.telemetry` cannot be
opened as project documents. Invalid paths, duplicate watch bindings, invalid
intervals and unsupported view modes are refused before presentation restoration.
The host-only `ProjectPresentation` helper exposes `capture`, `restore`,
`unresolved`, `unavailableCount` and `forgetUnresolved`; it borrows the existing
Session, provider and OpenFiles. This project facility belongs to the Client,
not to the portable SDK or a second persistence subsystem inside UX.

The metadata file is published through `QSaveFile`, and layout files are saved
separately through their existing workspace owner. This is not a transaction
covering every project file. A cooperative `QLockFile` prevents another Client
from opening the same project for writing. Ordinary local filesystems are the
intended target: symbolic links, junctions and linked path components are
refused at project/file boundaries. This is not a security sandbox against a
hostile process racing filesystem changes, a database, or a guarantee for all
network filesystems. Back up a project using normal file tools while it is closed.

## Boundaries and checks

Projects do not yet provide a recorder, unlimited sample history, restoration of
multiple Trend series, or an editor dock per document. The current Trend is
bounded live presentation, not a recording. These remain separate
[roadmap](ROADMAP.md) slices.

Maintained checks cover metadata/locking (`ProjectStateCheck.cpp`), asynchronous
copy/cancel (`ProjectImportCheck.cpp`), checked local navigation (`ProjectFiles.cpp`),
name rebinding and no implicit device work over real localhost TCP
(`ProjectPresentationCheck.cpp`), and the integrated window (`ProjectWorkflow.cpp`).
Run them through the [client test instructions](../tests/README.md); the focused
window options are `--project-check` and `--project-presentation-check`. Those
checks are not physical STM32, network-filesystem or power-loss qualification.
