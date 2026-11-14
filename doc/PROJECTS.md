# Projects

A project is a folder containing the Client's working files and saved workspace.
Create or open one before opening a file in the Viewer, making a working copy
of a device file, or starting a recorded Watch run. Connecting to a device,
inspecting its tree and reading a selected Field in Details do not require a
project. The window's Watch Start and F5 actions do require one.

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

Without a project, a file operation or Watch Start offers New or Open project and continues
after a successful choice. Cancelling does not create a temporary working
project. A project can also be selected explicitly on the command line:

```powershell
.\telemetry-qt-client.exe --create-project C:\measurements\bench-a
.\telemetry-qt-client.exe --project C:\measurements\bench-a
```

These options are mutually exclusive and do not imply `--connect`.

Project changes wait for imports, transfers, foreground requests and Watchlist
recording to finish. Stop polling and let the accepted read and storage flush
finish first. Unsaved local file edits offer Save,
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
    source_<token>/
      recordings/
        history.sqlite     exact Watch history, shared by explicit runs
        history.sqlite-*   SQLite-managed sidecars while open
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
- The selected history database and recorded series. Its path is relative to
  the project; restoring it opens only local history with following off. It
  does not connect, poll or resume a recording. Recorded samples already live
  in the database rather than in `project.json`.

Watch bindings store the original **group name and endpoint name separately**,
and a value inside a struct or array Field adds its **member** apart (`Gain`,
`[3]`, `Phase[2].Offset`), so a name with dots stays unambiguous.
They do not store schema-local numeric Field IDs or translated presentation
labels. For example, group `a.b` plus Field `c` differs from group `a` plus Field
`b.c`. At the next admission each binding is resolved against the current
Descriptor, never rebound to a Field with a coincidentally reused ID. A binding
the device lacks stays a row of the Watchlist, in its place, that says "Not on
device" ("Can't watch" with the reason when it is on the device but names
nothing to watch); it is read on a device that has it and saved from the
Watchlist like any other row. The Watchlist keeps its rows across a
disconnect and finds them again on the next device itself, so an admission
changes it only while a restored Watchlist still waits for its first device.
An interval is 0–60 000 ms; 0 means continuous low-priority polling *when the
user starts it*. A Watchlist holds up to 1 024 rows (scalar Fields and values
inside struct and array Fields) and uses the existing provider's sequential
portions; a saved list does not create a new client or FIFO. The Watchlist's
`version` is 1 while it holds whole Fields only, so an older Client still opens
the project, and 2 once it holds a value inside a Field:
`{"group": "device", "name": "Config", "member": "Gain"}`. Version 1 entries have
two keys; version 2 entries two or three, the member a non-empty string.

How the Watchlist is shown is saved beside it as `view`:
`{"tree": true, "folded": ["device.Config"], "format": "hex", "rowFormats":
{"device.Config.Gain": "dec"}}`. `tree` chooses the list of whole paths or the
tree grouped by path; `folded` holds the paths of the tree's folded nodes, at
most 4 096, kept whether or not those nodes have rows now. `format` is how the
Watchlist shows its numbers (`original`, `dec` or `hex`, Original when absent)
and `rowFormats` the rows that have a form of their own, by path, at most 4 096. The view
is applied as soon as the project opens, connected or not, and changes neither
the version nor the rows; an older Client ignores it and shows a list.

Unavailable local documents remain saved. Opening the project offline retains
the desired names while waiting for a device; it does not treat every offline
Field as missing. Project settings can forget confirmed unavailable documents
explicitly; a Watchlist path a device lacks is removed from the Watchlist like
any row. Forgetting changes saved metadata only; it does not remove Watchlist
rows, close documents, discard drafts or issue a device request.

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
      "mode": "readMany",
      "view": {"tree": false, "folded": [], "format": "original", "rowFormats": {}}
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

Keep a project on a local disk. Two things the Client relies on do not hold in a
network folder (SMB, NFS, a synchronised cloud folder):

- **The locks never expire.** `project.lock` and each recording's `.lock` are
  taken with no stale time, so a lock left by a Client that crashed or a computer
  that lost power is never taken over by itself. The next Client refuses the
  project with "Another writer owns ..." until the lock file is deleted by hand,
  which is safe only once no Client has the project open anywhere.
- **SQLite's WAL needs shared memory between its readers and its writer.** A
  network filesystem does not provide it, so a recording there may be refused,
  read inconsistently by Trend, or damaged. The Client does not detect the
  filesystem type and does not refuse such a folder.

## Boundaries and checks

The window records explicit Watch runs into project-owned SQLite databases and
can reopen one historical series in Trend, including while disconnected. See
[Watch history](HISTORY.md) for the user workflow and
[Recording storage](RECORDING_STORAGE.md) for ownership and bounds.

There is no unlimited storage guarantee, automatic retention/deletion, Grafana
integration, history export, multiple-series overlay, or editor dock per
document. Those remain separate [roadmap](ROADMAP.md) slices. Earlier recording
proposals in that roadmap are design history; the implemented contract is in
the two documents linked above.

Maintained checks cover metadata/locking (`ProjectStateCheck.cpp`), asynchronous
copy/cancel (`ProjectImportCheck.cpp`), checked local navigation (`ProjectFiles.cpp`),
name rebinding and no implicit device work over real localhost TCP
(`ProjectPresentationCheck.cpp`), and the integrated window (`ProjectWorkflow.cpp`).
Run them through the [client test instructions](../tests/README.md); the focused
window options are `--project-check` and `--project-presentation-check`. Those
checks are not physical STM32, network-filesystem or power-loss qualification.
