# Projects

A project is a file, `bench-a.tproj`, inside the folder that holds its working
files: recordings, device copies, imports and your own files. Create or open one
before opening a file in the Viewer, making a working copy of a device file, or
starting a recorded Watch run. Connecting to a device, inspecting its tree and
reading a selected Field in Details do not require a project. The window's Watch
Start and F5 actions do require one.

## Start and reopen

1. Choose **File > New project…** (`Ctrl+Alt+N`). The dialog asks for a
   **Name** and a **Location** (**Browse…** picks a folder), with **Create a
   folder for the project** on. Below them it shows what it will make —
   "Creates C:\measurements\bench-a\bench-a.tproj" — or why it cannot:

   | Words | When |
   | --- | --- |
   | Enter a name. | the name is empty |
   | Use a name without \ / : * ? " < > \|. | the name holds a character a file name cannot |
   | C:\measurements\bench-a already holds a project. **Open it** | the new folder is a project's folder |
   | C:\measurements already holds the project rig-b. Choose another location. | without a folder of its own, the location is a project's folder |
   | This location is inside the project bench-a. Choose one outside it. | the location is a project's folder or inside one |

   What the words themselves say is told as you type. The disk is asked once, when the
   typing has rested for a quarter of a second, and not in the window's thread: a location
   that is slow to answer, such as a share out of reach, does not hold the keys up, and the
   dialog says "Checking the location…". **Create** and Enter wait for that answer; nothing
   is made on disk before. Making the project itself is still done in the window's thread.
2. Use the **Project** section in the Files dock to browse local files. Its
   header names the project; its tooltip says where the file is
   ("bench-a.tproj in C:\measurements\bench-a"), and **Show the project file in
   its folder** opens that folder. The **Device** section lists the connected
   device's files independently. Opening a project never connects a device.
3. **File > Open file…** (`Ctrl+O`) opens a file already inside the project. A
   file outside it is imported into `imports/`, and the Viewer opens that copy.
   The external original is not edited.
4. Choose **File > Save project** (`Ctrl+Alt+S`), or close normally, to save the
   workspace. **File > Open project…** (`Ctrl+Alt+O`) opens a `.tproj` in the
   system's dialog ("Telemetry project (*.tproj)"); the second filter,
   "Older Telemetry project (project.json)", finds a project an earlier version
   made (see [Projects from earlier versions](#projects-from-earlier-versions)).
5. **File > Close project** saves it, closes its documents and leaves the window
   as without a project: the Watchlist, how it was shown and read, the Plot's
   curves and the history go with the project; a connected device stays
   connected. A project made while another is open starts just as clean. Fields
   chosen with no project open are different: a new project keeps them as they
   are shown, and an existing one opened by Start polls them under its own view.
6. **File > Save project as…** copies the project, never moves it (see
   [Save as](#save-as)).

## Save as

**Save project as…** opens the New dialog as **Save project as**: the name
proposed is "bench-a copy", beside the project, and the copy always gets a new
folder. **Leave recordings out (2.8 GB)**, off by default, leaves
`devices/<source>/recordings/` behind and drops the saved Trend selection
(`recordingView`) from the copy. The preview says what happens: "Copies 3.4 GB
to D:\rig-b\rig-b.tproj and opens the copy. bench-a stays as it is." A drive
without room says so before anything is copied: "D: has 1.1 GB free; the copy
needs 3.4 GB. Leave recordings out, or choose another drive."

The project is saved first and the Trend's database closed; then a worker
copies every file of the folder but `*.lock`, SQLite's `-shm`, the import
staging and another project's `.tproj` beside its own, in 64 KiB blocks (the engine imports use), under **Saving a copy of
bench-a**, "Copying 1.2 GB of 3.4 GB", with Cancel ("Cancelling…" until it
stops). Each file keeps the time it was written, by which the newest kept Modbus
map is told. It is flushed to the disk itself, a large one every 64 MiB, before the
copy's `.tproj` is written, last: a copy without it is never a project, and the files of
one with it have been given to the disk whole. Stopped — cancelled or failed — it removes exactly the files and
folders it made: "Save as cancelled. Nothing was left in D:\rig-b." in the Log,
or "The copy stopped: <file> could not be read: <reason>. Nothing was left in
D:\rig-b; bench-a is unchanged." Made, the window opens the copy; the project
stays as it was. Closing the window during a copy cancels it first.

**Project file missing** offers Save project as… too: the work in the window is
copied with the folder's files to a new place, and the file that went is not
made again.

## Recent projects

The last ten projects created or opened are listed, newest first: in
**File > Recent projects** (each "bench-a — C:\measurements\bench-a", then
**Clear the list**), on the Start card, in the Files section while no project is
open (three), and in "Open a project first" (five). A row shows the name, its
folder and when it was last opened ("C:\…\bench-a · yesterday"); × takes it
off the list. The list keeps only paths and times, in `recent-projects.ini` under
the program's settings folder (`%LOCALAPPDATA%\Telemetry\Telemetry Client`), the one
setting kept outside a project. Every window shares the list: a window reads it
again before it writes a change, so what another one opened stays, the newest use
first, and what another one removed stays removed. While another program holds the
file, for itself or only to read, the list is left as it is, and the change is written
with the next one or as the window closes. Whether each project is still there is asked off
the window's thread, since a disconnected drive may take long to answer. It is asked
one question at a time, and the program's end does not wait for the answer. A file
that is gone reads "Not found · C:\…" and, chosen, asks:

> **Project not found**
>
> bench-a.tproj is not in C:\measurements\bench-a. It may have been moved or renamed, or
> be on a drive that is not connected.
>
> **Find it…** · **Remove from the list** · **Cancel**

Beside that list, in `cache\descriptions`, lie the descriptions of the devices that the program has seen, so that the next start does not read them
again ([what is kept](../third-party/telemetry-ux/doc/QmlElements.md#a-device-that-was-here-before)). They belong to no project. It is a cache: it may be emptied at any time,
and that costs one reading.

Renaming a project moves its entry with it.

## Where to start

While no project is open and no device is connected, the Watchlist's place shows
the Start card: **Open a project** (the recent ones, then New project… and Open
project…; without any, "A project keeps your recordings, files and Watchlist
together."), then **Connect to a device**. The project part stays out of sight
while a dropped connection waits for Reconnect.

A project keeps the last connection made while it was open — the method and its
settings, never a secret — and selects it when it opens, first on the Start card
as "Used with bench-a". Opening a project never connects; a device given with
`--host` is selected over it.

Polling and file operations need a project. Without one they ask **Open a project
first**, naming what waits: "Polling records its values into a project. Open or
create one, and polling starts." or "Files you open or download are kept in a
project. Open or create one, and the file opens.", with five recent projects,
New project…, Open project… and Cancel.

The window title is "bench-a — Telemetry Client", and with a device connected
"power-analyzer — bench-a — Telemetry Client".

Without a project, a file operation or Watch Start offers New or Open project and
continues after a successful choice. Cancelling does not create a temporary
working project. A project can also be given on the command line, as its file or
the folder that holds it:

```powershell
.\telemetry-qt-client.exe C:\measurements\bench-a\bench-a.tproj
.\telemetry-qt-client.exe --project C:\measurements\bench-a
```

The argument is how a double-clicked `.tproj` arrives: one window per project.
Neither form implies `--connect`, and a project from an earlier version given
this way is converted without asking (the Log says so).

Project changes wait for imports, transfers, foreground requests and Watchlist
recording to finish. Stop polling and let the accepted read and storage flush
finish first. Unsaved local file edits offer Save, Discard or Cancel before a
switch; Cancel keeps the old project and editors. An unavailable or locked
target does not replace the active project.

## One window, one project

A project is open in one window at a time. Opening it a second time is refused
with the window that has it in mind:

- "bench-a is already open in another Telemetry Client window. Switch to that
  window to work with it."
- "bench-a is open on BENCH-PC-2. Close it there, then open it here." when the
  lock was taken on another computer.

When the project was given at start (a double-click, the argument), the second
program shows that sentence in a small window of its own and exits when it is
closed: no empty main window.

## Closing while the device has not answered

A Command, a Service or a Batch with one may be done already when the window is asked to
close. The window waits for the answer and closes then. When that takes longer than a
moment it asks:

> **Waiting for a Service**
>
> The device has not answered actions/Sweep yet. The window closes when it does.
>
> The device may have run it already. Closing now does not take it back and loses the answer.
>
> **Wait for it to end** · **Close now** · **Cancel**

Waiting is the default. Refused, failed or never answered, the window stays open with
Details, or the Batch, in front. A file being written to the device is asked about in the
same way, at once.

## Renaming and moving

The project's name is its file's name. **Project settings…** shows the file,
read-only, and a new name there renames it: "Renames the file to rig-b.tproj.
Its folder keeps its name." Renaming never replaces another file. Renaming the
file in Explorer renames the project the next time it opens.

Move a project as one item: its folder. Paths inside it are relative, so the
folder can go anywhere.

- **The file moved or renamed while open.** Saving never makes it again. A save
  — Save project, a switch, Close project or closing the window — asks
  **Project file missing**: "bench-a.tproj is no longer in C:\measurements\bench-a,
  so the project cannot be saved there. If you renamed or moved it, close the
  project and open the file from its new place." **Save project as…** keeps the
  work in a copy; **Close without saving** closes it (and goes on with the switch
  or the close); **Cancel** keeps it open.
- **The file without its folder.** A `.tproj` copied on its own opens, its
  documents unavailable, and one problem says what happened: "bench-a.tproj has
  no files beside it: its recordings and files were not copied with it."

A folder is meant for one project: New makes none in a project's folder or anywhere
inside it. A folder may still come to hold two `.tproj` files, by a copy made in
Explorer. Either is opened by its file: Open project…, a recent row, the argument. The
folder alone does not say which, and is refused: "C:\x holds two project files, a.tproj
and b.tproj. Open the one you want by its file, with File > Open project." The two share
the folder's `files/`, `devices/`, layouts and lock, so one window at a time works in it:
"Another Telemetry Client window has a project in C:\x open. Close it there, then open b
here."

## Where things live

```text
bench-a/
  bench-a.tproj            the project: its state (Watchlist, open files, views)
  .telemetry/              this computer's state, never a document
    project.lock           held while the project is open
    layout.json            Measure arrangement
    layout.json.files      Files arrangement
    layout.json.diagnose   Diagnose arrangement
    ui.ini                 project zoom and selected perspective
    models/<device>/telemetry/
                           descriptor.bin and modbus.bin, kept at each
                           connection (MB-1c): the Modbus map exports
                           without the device; never in the device's folder.
                           One that can't be read is left as it is, and one
                           that can't be kept is said in the Log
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

The `.tproj` lives inside its folder, as a KiCad, Qt Creator or Visual Studio
project does: the folder is the root every project path is relative to, and the
project moves as one item. `.telemetry/` is like Visual Studio's `.vs/`.

Conflict copies and import staging also remain inside this project; what a
killed import left of its staging is removed when the project is next opened.
The normal working path has no fallback beside the executable, in application
data or in an application-created temporary project. With no project, the default
layout is kept in memory; an explicit `--layout-file` remains a separate
host/test option.

The Project tree hides the root `.telemetry` directory and the project's own
`.tproj`. User dotfiles, a nested user directory named `.telemetry` and a `.tproj`
below the root remain visible. Directory enumeration is lazy and follows
filesystem changes. Enter opens a file or expands a directory; the context menu
offers Open, Copy path and Show in folder. The tree itself never renames, deletes
or edits files.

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

- Its Files section proportions, and its workspace arrangements and zoom.
- Open local documents and their requested view modes: automatic, decoded,
  table, text or hex. Paths are relative to the project, so moving the whole
  folder does not depend on its former absolute path. Restoring a document reads
  its local copy; it does not download it again. Already-open documents are not
  reloaded, so restoring the state cannot overwrite their unsaved edits.
- The ordered Watchlist bindings, interval and explicit ReadMany/Individual
  preference. Live samples, a running poll and unfinished operations are not
  saved or resumed.
- The selected history database and recorded series. Its path is relative to
  the project; restoring it opens only local history with following off. It
  does not connect, poll or resume a recording. Recorded samples already live
  in the database rather than in the `.tproj`.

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
changes it only while a restored Watchlist still waits for its first device, or for a
device that was busy when the project was opened.
An interval is 0–60 000 ms; 0 means continuous low-priority polling *when the
user starts it*. A Watchlist holds up to 8 192 rows (scalar Fields and values
inside struct and array Fields) and uses the existing provider's sequential
portions; a saved list does not create a new client or FIFO. A project saves
them all, and a recording takes them all
([What a recording takes](WATCHLIST_SCALE.md#what-a-recording-takes)). The
Watchlist's `version` is 1 while it holds whole Fields only, and 2 once it holds
a value inside a Field: `{"group": "device", "name": "Config", "member": "Gain"}`.
Version 1 entries have two keys; version 2 entries two or three, the member a
non-empty string.

How the Watchlist is shown is saved beside it as `view`:
`{"tree": true, "folded": ["device.Config"], "format": "hex", "rowFormats":
{"device.Config.Gain": "dec"}}`. `tree` chooses the list of whole paths or the
tree grouped by path; `folded` holds the paths of the tree's folded nodes,
kept whether or not those nodes have rows now. They are folded when the project
opens too, but for the branches of values the user has just chosen for it (Start
without a project). `format` is how the
Watchlist shows its numbers (`original`, `dec` or `hex`, Original when absent)
and `rowFormats` the rows that have a form of their own, by path, at most 32 768, as
many as the Watchlist keeps. The view
is applied as soon as the project opens, connected or not, and changes neither
the version nor the rows. A view that is invalid or too long costs itself alone: the
rows, the open documents and the Plots open, and Problems says in one line that
the saved view can't be used. The file is not touched until the project is saved,
by hand or at closing; then the view on the screen takes the old one's place, the value
limits included, and Problems says that too, so that who wants the old one copies the file first.

Unavailable local documents remain saved. Opening the project offline retains
the desired names while waiting for a device; it does not treat every offline
Field as missing. Project settings can forget confirmed unavailable documents
explicitly; a Watchlist path a device lacks is removed from the Watchlist like
any row. Forgetting changes the saved state only; it does not remove Watchlist
rows, close documents, discard drafts or issue a device request.

- The connection last made with it (`connection`: method, settings, label),
  selected on open and never connected by itself.

The project does not save a connection's credentials, automatically reconnect,
enable mutations, resume file Live mode, or repeat Command/Service/Write work.
Recent connections remain separate presentation state, kept in memory with the
default settings rather than in the project. Restoring watch metadata never
changes the Details selection or applies its draft.

## Format and ownership

The `.tproj` is a UTF-8 JSON document of at most 8 MiB, wherever it is written or
read. It is written without line breaks and indents; one that has them, as Client 1.2.0
and earlier wrote it, opens as before, and so would this one, shown here with them for the reader:

```json
{
  "format": "telemetry-project",
  "version": 2,
  "state": {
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

The name is not in the file: it is the file's name. `devicePath` is optional
metadata for a local copy of a device file, not a host filename or permission to
write that device. Neither `.telemetry/` nor the `.tproj` can be opened as a
project document. Invalid paths, duplicate watch bindings, invalid intervals and
unsupported view modes are refused before presentation restoration. The
host-only `ProjectPresentation` helper exposes `capture`, `restore`,
`unresolved`, `unavailableCount` and `forgetUnresolved`; it borrows the existing
Session, provider and OpenFiles. This project facility belongs to the Client,
not to the portable SDK or a second persistence subsystem inside UX.

`ProjectState.generation` changes when another project, or none, takes the open
one's place (create, open, close, and the switch to a copy after Save as), never
on a save or a rename: per-project memory such as an undo history starts again
when it changes.

The `.tproj` is published through `QSaveFile`, and layout files are saved
separately through their existing workspace owner. This is not a transaction
covering every project file. The window does not hold the `.tproj` open while
the project is: `QSaveFile` replaces the file by a rename, which an open handle
would block; the check before every save covers a file that went. A cooperative
`QLockFile`, `.telemetry/project.lock`, prevents another Client from opening the
same project for writing. Ordinary local filesystems are the intended target:
symbolic links, junctions and linked path components are refused at
project/file boundaries. This is not a security sandbox against a hostile
process racing filesystem changes, a database, or a guarantee for all network
filesystems. Back up a project using normal file tools while it is closed.

A project may lie at any depth. Past Windows' MAX_PATH (260 characters) the
project lock, like each recording and its lock, is handed to Windows by its
extended-length name (`\\?\C:\...`): QLockFile deletes its file only under that
name, so with the plain one a closed project would stay locked to the window
that made it. telemetry-ux's `Telemetry/Recording/LocalPath.hpp` holds that spelling and the one check for
linked path components every project, import and recording path passes.

Keep a project on a local disk. Two things the Client relies on do not hold in a
network folder (SMB, NFS, a synchronised cloud folder):

- **The locks never expire.** `project.lock` and each recording's `.lock` are
  taken with no stale time, so a lock left by a Client that crashed or a computer
  that lost power is never taken over by itself. The next Client refuses the
  project with "… is open on …" until the lock file is deleted by hand, which is
  safe only once no Client has the project open anywhere.
- **SQLite's WAL needs shared memory between its readers and its writer.** A
  network filesystem does not provide it, so a recording there may be refused,
  read inconsistently by Trend, or damaged. The Client does not detect the
  filesystem type and does not refuse such a folder.

## Projects from earlier versions

An earlier version kept a project as a folder with `.telemetry/project.json`
(format version 1) and a display name inside it. Opening such a project — its
folder, or its `project.json` through the "Older Telemetry project" filter —
asks once:

> **Convert an older project**
>
> bench-a was made by an earlier version. Opening it adds bench-a.tproj to its
> folder; open the project from that file from now on. Earlier versions can no
> longer open it. Recordings and files stay where they are.
>
> **Convert and open** · **Cancel**

The command line converts without asking. Either way the Log says "Converted
bench-a to C:\measurements\bench-a\bench-a.tproj." The conversion
(`app/project/ProjectMigration.cpp`, the only code that knows the older form):

1. takes `.telemetry/project.lock`, the lock earlier versions take, so a project
   still open in one is refused and nothing is written;
2. reads the version 1 `project.json`;
3. writes `<name>.tproj` with `QSaveFile` — the display name, else the folder's
   name, without the characters a file name cannot hold — then reads it back and
   compares;
4. only then removes `project.json`.

It moves no data: the folder stays the root, so every recording, import and
device copy is where it was. It is one-way, and safe to repeat or interrupt: cut
short before step 3 publishes, the next open converts again; cut after it, the
`.tproj` is the project and the leftover `project.json` is removed.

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

Maintained checks cover the project file, the lock (past MAX_PATH too), New's
refusals and renaming (`ProjectStateCheck.cpp`), the conversion of earlier projects with a real
recording past MAX_PATH (`ProjectMigrationCheck.cpp`), Save as with its
exclusions, Cancel, a failed read, a disk that refuses, the files' times and a deep target
(`ProjectCopyCheck.cpp`), the recent projects of two windows (`RecentProjectsCheck.cpp`), the
questions New asks the disk (`ProjectPlanCheck.cpp`),
asynchronous copy/cancel (`ProjectImportCheck.cpp`), checked local navigation (`ProjectFiles.cpp`), name
rebinding and no implicit device work over real localhost TCP
(`ProjectPresentationCheck.cpp`), and the integrated window (`ProjectWorkflow.cpp`).
Run them through the [client test instructions](../tests/README.md); the focused
window options are `--project-check`, `--project-start-check` and
`--project-presentation-check`. Those checks are not physical STM32,
network-filesystem or power-loss qualification.
