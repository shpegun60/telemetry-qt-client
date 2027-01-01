# The Device files dock and its viewers

The owner asked for this on 11 November 2026. It is an optional dock that lists the
device's files, downloads them and opens each one in a viewer chosen by what the
file is. The slices are F-1 to F-3 in the [roadmap](ROADMAP.md). This document holds
the design. The SDK plan for F-1 is added below once the architect has settled it.

## Current project storage (13 November 2026)

The Files dock now has independent **Project** and **Device** sections. Viewer
working files, device copies and reference bytes belong to an explicitly chosen
project folder. Opening an outside local file imports a copy into that project;
there is no implicit executable-directory, application-data or temporary-folder
fallback. Saved local documents can be restored without downloading them again.
Explicit Download/Save as exports still let the user choose another destination.
See [Projects](PROJECTS.md) for New/Open, storage, restoration and limits.

The dated design sections below retain their original proposals and checkpoints;
in particular the 11 November folder policy is superseded by project storage.

## What the device gives today

The device serves a flat Resource filesystem:
- **List** returns the file names. The names carry paths, for example
  `/telemetry/descriptor.bin`.
- **Stat** returns a size and the Readable and Writable flags. It gives no format and
  no time.
- **Read** returns a file in pieces. Its cursor can expire (`CursorExpired`).
- **Write** stores a file.

Today a device lists only the files it registers: `descriptor.bin`, `session.bin`
and `read-many.bin`. Logs and configurations appear once the firmware registers
them. A file's format and its time need F-1 or later SDK work.

## Formats and codecs

A file's **format** is how its bytes are laid out. The name ending, `.bin` for every
system file today, says nothing about it. A **codec** reads one or more formats: it
decodes the bytes into something a viewer shows - a table, the descriptor's
catalogue, text - and later it can encode them back for writing. A codec is tied to
a format, not to a file: every event log opens with the same codec, however many
logs there are.

**While Telemetry is in development there are no standard formats yet**, so nothing
is registered or versioned. A file's format follows from its path, by a convention
written down for the firmware developer:

- **A document in the SDK, "Device file conventions",** says which files a device may create,
  what goes in each and what it must be called. It is written with F-3, once the
  first formats settle. Firmware developers read the SDK, so it lives there; this
  page links to it.
- **The system files** - `/telemetry/descriptor.bin`, `session.bin`,
  `read-many.bin` - are written by the SDK itself, under fixed paths, and the SDK
  has a codec for each.
- **Tables** - values, settings, logs - are proposed as UTF-8 CSV with a header
  row, for example `/logs/events.csv` or `/settings/gains.csv`. A CSV describes
  itself, so the table viewer shows any of them without a codec of its own.
- **Plain text** is UTF-8 in `*.txt` or `*.log`.
- **Anything else** opens as text when it is valid UTF-8 and as hex otherwise.

A file's format is found in this order:
1. the SDK's system paths;
2. the documented conventions (the folder and the name ending);
3. a sniff of the content.

Kept for later, once formats are stable and versioned:
- versioned format names such as `log.events/1`;
- a device giving each file's format when it registers it, published in an index
  file such as `/telemetry/files`;
- a four-letter signature at the start of each new binary format, as `TEQ1`,
  `TRM1` and `TBM1` already have.

A format is shown by the readable name its codec gives, such as `Event log`, in
the Format column and the viewer's footer. A technical name appears only in the
tooltip and in Properties. The file's own name is never replaced by either: the
tree row and the viewer's tab always carry the name the device gave.

### Any file opens; a codec is a parser and a view

Every file opens. Text and hex are always there; a file whose format has a codec
opens in the codec's view first, with a `Codec | Text | Hex` switch.

A codec has two parts, kept apart on purpose:
- **The parser** turns bytes into data - a table, the descriptor's catalogue. It lives
  in the SDK, without Qt, so the Qt program, the web pages and the command-line tool
  use the same one.
- **The view** shows that data. It lives in telemetry-ux, and one view serves many
  codecs: every table format (CSV logs, settings, values) opens in the one
  `TableViewer`. A new table format needs a parser, not a new window.

The registry pairs them: format → parser → view.

### A file that needs another file

Some formats only make sense with a companion. `/telemetry/values.bin`, an SDK
system file, holds the current value of every Field and carries the descriptor's
fingerprint in its header; it can only be read with that descriptor. So a codec
declares the companions it needs, and the program finds them:

1. **A live device:** the descriptor read at connect.
2. **Files on disk:** the companion's standard name beside the file - downloads keep
   the device's folders, so `values.bin` and `descriptor.bin` sit together. If it is
   not there, the program asks for it: Open with descriptor….
3. **Always checked:** the fingerprint in `values.bin` must equal the descriptor's.
   If it does not, the view says so with both fingerprints, so a wrong descriptor
   never shows a plausible but false table.

Downloading `values.bin` offers to download `descriptor.bin` with it, so the file can
be opened later.

**Values as a live table.** The values codec shows `values.bin` as a table - Path,
Type, Value - with Refresh and Live: Live reads the file again every N milliseconds,
so the table updates in place. `values.bin` reads the Fields through the Resource
file API; different portions may observe different moments. A coherent
multi-field snapshot requires an explicit device-side snapshot policy or an
application-defined aggregate Field. In files-only mode there is no descriptor,
so the view says so and offers
hex, or a descriptor from disk.

The codecs for the system formats live in the SDK without Qt, so the Qt program,
the web pages and the command-line tool share them. The registry that maps a format
to its codec and its viewer lives in telemetry-ux. The program can register codecs
of its own.

## Layout

There are two docks.

**Device files** (`telemetry.deviceFiles`):
- It is hidden by default and opened from View › Device files. The name tells
  it apart from files on this computer, which File › Open file… opens.
- It opens tabbed with the Device tree, because both are catalogues of the device.
- It is 260 to 360 px wide.

**Viewer** (`telemetry.viewer`):
- It holds the opened files as document tabs, like an IDE's editor area.
- It is created on the first Open and tabbed with the Watchlist in the centre,
  where tables have room.
- Its position is kept in the saved layout. A project's documents are restored
  from their local copies; opening a project does not reread them from the device.

```
 Device files                                  [⇱][×]
 [Filter by path…                    ] [Refresh]  [⋯]
 ─────────────────────────────────────────────────────
  Name                          Size       Access
  ▾ [–] telemetry            3 files · 4.3 KiB
      [x] descriptor.bin       4.2 KiB     read
      [ ] session.bin            16 B      read, write
      [x] read-many.bin          96 B      read
  ▾ [ ] logs                 1 file · 128 KiB
      [ ] events.log         128.0 KiB     read
 ─────────────────────────────────────────────────────
  2 files selected · 4.3 KiB  [Open]  [Download 2 files…]
 ── Transfers ─────────────────────────────────────────
  events.log  ███████░░░░  96 / 128 KiB · 42 KiB/s  Cancel
  2 more waiting                               Cancel all
```

### The tree

- **Names are the device's own.** Every file and folder is shown exactly as the
  device registered it - `descriptor.bin` stays `descriptor.bin`. Nothing is
  renamed, hidden, translated or sorted into folders of the program's own; the
  tree is the device's paths split at `/`. A readable format name only ever
  appears in the Kind column, beside the name, never instead of it.
- **An icon says what each file is** (the designer's set, 13 November 2026),
  16 px before its name, folders included so every name starts at one x:
  - the program's own files have their own symbols in the one hue the list
    spends, `Theme.fileProgram` (lavender): the descriptor a hierarchy, values
    a gauge, identity a name tag, session two arrows, the read-many and batch
    capability records a switch;
  - the formats a view of the program opens are bare symbols in
    `textSecondary`: CSV a table, text three lines, JSON a pair of braces;
  - a file a host's codec takes by its path is a page with a rhombus
    (`OpenFiles::codecForPath`, wired by `connectTelemetryDevice`), any other
    file a plain page - Binary, opened in Hex.

  Colour is never the only cue: each program file has a shape of its own, the
  Kind word and a tooltip ("Descriptor. The program reads it to learn the
  device's Fields, Commands and Services.").
- **Folders** are virtual, built from the path segments. A folder row shows
  `n files · total size` in muted text.
- **Selection chooses the files to download**, as in a file explorer (13
  November 2026, in place of check boxes). It holds files only and is kept by
  path, so it survives Refresh; a file no longer listed leaves it.
  - A selected file is highlighted: the full selection colour while the list
    has the keyboard, a quieter one (`Theme.stateSelectedInactive`) while it
    does not.
  - A folder is never highlighted. It stands for its files: clicking it selects
    the files below it the device lets us read, and a folder holding selected
    files shows how many in a small pill beside its size, with "3 of 6 files
    selected" on hover (and "(2 can't be read)" when some cannot). The pill
    wears the selection's own fill, quiet with it when the list lacks the
    keyboard, and becomes a capsule from two digits.
  - A file the device does not let us read is dimmed, and its access
    letters (`-w-`, `---`) say why without a pointer and not by colour alone;
    the row tells a screen reader ("Can't be read from the device, so it can't
    be downloaded"). It can still be selected by a click, its text then as
    legible as any selected row's; Download skips it and says how many it
    skipped. Select all, a folder and Space on a folder take readable files
    only.
- **The current row** (the keyboard cursor) is framed while the list has the
  keyboard, a pixel inside the row so a selected neighbour never hides its
  edge; it is what Open acts on.
- **Size** is right-aligned in tabular digits, from
  `QLocale::formattedDataSize(size, 1, DataSizeIecFormat)`. The exact byte count is
  in the tooltip.
- **Access** is three letters at every width, in the fixed font, as `ls`
  writes them: read, write, and `s` when the device keeps what is written
  across a restart (its Savable flag; a file that can be written only). The
  marks are `rws`, `rw-`, `-ws`, `-w-`, `r--`, `---`, and `···` until Stat
  answers. Letters weigh more than dashes; on a file that cannot be read all
  keep their weight, being the reason the row is dimmed. Each says itself in
  words on hover ("Read and write. You can open, download and write it; what
  is written is kept until the device restarts.") and to a screen reader, and
  the column's header `rws` explains the letters.
- **Kind** is a column from 360 px, where the access words were: what the icon
  says in a word - Descriptor, Values, Identity, Session, Capability, JSON,
  CSV, Text, Binary, or a host codec's name; a folder's file count.

### Downloading

Files are downloaded for two uses, and both decide how:
- **Feeding the static generators and static clients.** The downloaded
  `descriptor.bin` is the input of the SDK's static interface generator and of a
  static client. So a download is the device's bytes exactly: nothing is decoded
  or re-encoded, the file keeps its device name, its size is checked against Stat,
  and a descriptor's fingerprint is checked against the one read at connect: one
  of another fingerprint is kept as downloaded, and its row says so and stays
  (FL-1f).
  A file that grows while it is read, such as a log, is complete at the length
  where the device reports its end; it is not reported as damaged for differing
  from the earlier Stat.
- **Analysing later, elsewhere.** The files are ordinary files, so any tool can
  read them, and File › Open file… opens them again in these viewers without a
  device.

- **What is downloaded:** Download acts on the selected files the device lets
  us read, and says what it leaves out: `Download 3 files… (1 can't be read)`.
  With none selected, it acts on the current file and says so:
  `Download events.log…`.
- **Where it goes:**
  - One file opens a save dialog with its name already filled in.
  - Several files open a folder picker, and the virtual folders become real
    subfolders there.
  - The last folder used is remembered.
- **Files that cannot be read** are skipped, and the skip is stated in words.
- **Partial files:** a download uses `QSaveFile` and commits its temporary file
  only when complete. A cancelled download never replaces the destination with
  a truncated file.
- **Order:** transfers run one at a time on the shared session, and the rest wait.
  The Watchlist keeps polling between the pieces of a transfer.

### The viewer

```
 ┌ descriptor.bin × ┬ events.log × ┬ gains.cfg × ┐
 │ [Summary][Endpoints][Bytes]      Compare with… ▾   Reload   Save as… │
 │ ……… content for this format ………                                      │
 │ /telemetry/descriptor.bin · 4.2 KiB · read 12:04:41                   │
 └──────────────────────────────────────────────────────────────────────┘
```

The viewer is chosen by the file's format and its codec:

- **Table** is for values, settings and logs.
  - Columns can be sorted and filtered, and they come from the codec.
  - Numbers are right-aligned in tabular digits.
  - A log level is shown as a word plus a glyph, never by colour alone.
- **Text** is read-only at first. Editing and writing back come later, behind
  `Changes allowed` and a confirmation that names the path and the size.
- **Hex** shows offset, 16 bytes and ASCII in the fixed font.
  - `Ctrl+G` goes to an offset.
  - A selected range is read as u8, u16, u32 and f32, little-endian.
- **Files without a codec** are sniffed. Valid UTF-8 with few control characters
  opens as Text, anything else as Hex. A `Text | Hex` switch is always there.
- **Files on disk:** File › Open file… (Ctrl+O) opens a downloaded file in the same
  viewers, with no connection needed.

### Rejected layouts

- **The viewer inside the Device files dock:** at 260 to 360 px it is too narrow for a
  table or a hex view.
- **One dock per file:** each would need its own unique name and its own restore
  logic. The one case that needs two files side by side, comparing descriptors, is
  a mode of the descriptor viewer instead.

## States

| State | Device files dock | Viewer |
|---|---|---|
| Not connected | An empty list with `Connect to see the device's files.` The toolbar is disabled | Open tabs stay. The footer reads `Read 12:04 · not connected`, and Reload is disabled |
| Only system files | The `telemetry` folder, then the muted line `Only system files so far. Logs and settings appear here when the firmware registers them.` | — |
| No files at all | `This device has no files.` | — |
| Loading | After 400 ms, a thin indeterminate bar and `Reading the file list…` on the first load. A refresh keeps the old rows. A size not yet known shows `—` | The tab opens at once with `Reading events.log… 40 / 128 KiB` and a bar. A table fills row by row |
| Read error | A banner: `Could not read the file list: <reason>.` `[Retry]`. A failed Stat shows `unavailable` in its row, with the reason in the tooltip | `Could not read events.log: the device refused it.` `[Read again]`. When the cursor expired: `The file changed while it was read.` |
| Downloading | A transfer row per file with `96 / 128 KiB · 42 KiB/s` and Cancel. The status bar shows `Downloading 3 files · 45 %`, and clicking it shows the dock | — |
| Finished | `Saved · Show in folder`. After several files: `3 files saved to D:\dumps · Show in folder` | — |
| Cancelled | `Cancelled · partial file removed`, muted, dismissed with ×. `Cancel all` gives one line | — |
| Connection lost | `Stopped: the connection dropped · Retry`. A retry starts from zero, because cursors expire | — |
| Disk error | `Could not write D:\…: <reason> · Retry` | — |

`descriptor.bin` opens from the bytes already read at connect, so it needs no
request. Its footer says `From this connection's discovery`, and Reload reads it
again.

## Keyboard and accessibility

**In the Device files tree:**

| Key | Action |
|---|---|
| Click, Ctrl+click | Select that row alone; add it or take it away |
| Shift+click, Ctrl+Shift+click | Select the rows shown from the anchor - the last row clicked or moved to alone, kept by path; with Ctrl, added to the rest. An unfolded folder in the range adds nothing (its rows speak for it), a folded one its readable files |
| Up, Down, Home, End, Page Up, Page Down | Move, the selection with it; with Shift extend it from the anchor, with Ctrl move alone |
| Left, Right | Fold or unfold a folder |
| Space, Ctrl+Space | Add the current row to the selection, or take it away; on a folder, its readable files - all of them taken away when all are selected |
| Ctrl+A / Esc (or Ctrl+Shift+A) | Select every readable file / select none |
| Enter | On a selected file, open every selected file (up to 16; with more, the current one); on any other file, open it; on a folder, fold or unfold it |
| Ctrl+S | Download |
| Ctrl+F, Esc | Focus the filter; Esc clears it and returns to the list |
| Ctrl+R | Refresh (F5 already belongs to the Watchlist) |
| Menu key, Shift+F10 | The row's menu: Open, Open as ▸ Table/Text/Hex, Download…, Copy path, Properties |

**In the viewer:**

| Key | Action |
|---|---|
| (on Open) | Focus moves to the new tab |
| Ctrl+Tab, Ctrl+Shift+Tab | Switch documents |
| Ctrl+W | Close the document |
| Arrow keys | Switch between Summary, Endpoints and Bytes |
| Enter on a column header | Sort; the sort direction is stated in words |

**Accessible names:**
- File: `descriptor.bin, Descriptor, used by the program, 4.2 kibibytes, read
  only`; `settings.csv, CSV, 146 bytes, read and write, kept across a
  restart`. Said as selected when it is; one that cannot be read has the
  reason as its description.
- A folder with selected files has "3 of 6 files selected" as its description.
- Folder: `logs, folder, 1 file`.
- Transfer: `events.log, 75 percent`.

**The end of a transfer** is announced with `Accessible.announce`, and focus is
never moved.

**Sizes and type:** rows are 32 px, link targets 24 px, and every row and button
has a focus frame. The dock uses body type for rows and caption for headers, totals
and the transfer line. Heading type appears only in the viewer's summary figures.

## The descriptor viewer

The Device tree answers "what can I do on the live device now". The file answers
questions about the catalogue itself:
- What exactly is it?
- What does it cost in bytes?
- What changed between two firmware builds?
- Is this saved file the one the device runs?

So it has three tabs and a Compare mode.

**1. Summary:**
- The full fingerprint, with a copy button.
- Figures for Fields, Commands, Services and groups, the total Field value bytes,
  and the largest Field.
- Value bytes by group as ranked horizontal bars, largest first, in one hue, each
  with its figure beside it.
- The protocol profiles (ReadMany, Batch). These come from the live device; for a
  file from disk the line reads `Profiles: not recorded in the file`.
- When the fingerprint differs from the connected device's, a banner:
  `This descriptor is not the connected device's (3f2a… against 9b10…).`

**2. Endpoints:**
- One flat table that can be sorted and filtered: Path, Kind, Type, Size, Access, Id.
- Size is `—` where it is not fixed. Access reads `read`, `read, write` or `call`.
- It is a table because there are hundreds of rows, and sorting by size or
  filtering by type is the question the tree cannot answer.
- `Copy as CSV`, and `Show in Device tree` when the fingerprints match.

**3. Bytes:** the hex viewer. Later, selecting an endpoint highlights its record's
bytes.

**Compare with… ▾** takes the live device's descriptor or a file on disk. The
Endpoints table then becomes a difference table:

```
 Compared with descriptor-fw-1.4.bin · 3 added · 1 removed · 2 changed
 [x] Only differences
 Change      Path               Before            After
 + Added     signals.Signal65   —                 u16 · 2 B
 − Removed   measure.Power      f64 · 8 B         —
 ~ Changed   device.Config      struct(3) · 12 B  struct(4) · 16 B
```

Each change is a glyph plus a word, and colour only repeats it.

**Rejected:**
- **A second tree with more columns:** it duplicates the Device tree, hides totals
  inside folding, and cannot show a file from disk or a difference.
- **A structured text dump:** it cannot be sorted or compared, and it is unreadable
  past a few dozen endpoints.

## Who owns what

### telemetry-ux

It holds no dock code and is driven by the host and its provider, like the other
panels:
- **`DeviceFilesModel`** (C++): the virtual folders and their totals, size,
  format and access roles, with file selection kept by device path. The panel
  controls the current row and visible Shift range; the model owns which files
  are selected.
- **`DeviceFilesPanel.qml`:** the toolbar, the tree, the action row and the transfers.
- **`DeviceFileTransfers`** (C++): one transfer in flight, chunked through the
  session, atomic local download through `QSaveFile`, cancellation and progress.
- **`OpenFiles` and the content codecs** (C++ and QML): map a format to its codec
  and viewer. A host can register its own. The format is found as in
  [Formats and codecs](#formats-and-codecs).
- **The viewers:** `FileViewer` selects `TablePane`, `TextPane`, `HexPane`,
  `DescriptorView` and the other codec views. The host owns document tabs.
- **`TelemetryFiles`, the `files` of a `TelemetrySession`** (C++, since 1.6.0 of the client): it owns the three models above and joins
  them: the folder of the copies, Open and Download, what has to be asked before a copy is replaced and in which order, the versions beside a
  copy, the old firmware's descriptor, the problems of the transfers. It has no window.

### telemetry-qt-client

- The two docks with their default places and the saved layout.
- View › Device files and File › Open file….
- The save and folder dialogs, and the remembered download folder.
- The status-bar transfer entry and the window-level shortcuts.
- Connecting the panel's provider to the session, as for the other panels.
- Where the copies are kept: `files().setFolder()` in `App.cpp`, the open project's `devices/`, and `""` without a project, so none is
  kept anywhere.
- The questions on the screen about a copy to be replaced and about files that are there (`ReplaceCopyDialog`, `DownloadQuestions`), which show what the library asks
  and give the answer; asking for a project first; the words in the Log and the status bar.
- The Viewer's dock is `TelemetryFilesTabs` of telemetry-ux with this window's own around it (`ViewerDock.qml`): no list as a first tab, no tools
  on the file's line, no questions, and Ctrl+Tab only where the dock is a window of its own. The keys that work from everywhere, Ctrl+W, Ctrl+Shift+W, Ctrl+Tab and Ctrl+S, are in `Main.qml`; those of the file are the tabs'.
- **Writing to the device is the library's** (not released yet: [what that changed](#writing-to-the-device-as-the-library-has-it)): the question is its `TelemetryFilesQuestion`, and a press on the toolbar
  or in the menu File is `tabs.write()`. Here is why it cannot be now where this window knows the way out, *Read-only* (`files.writeBlocked`), and that Transfers comes forward.

## Progress, everywhere, without blocking

The owner's rule: everything that loads or downloads shows its progress, and the
window never blocks while it happens. The device traffic is asynchronous already - one
request queue, replies as Qt events, the Watchlist polling between file pieces; large
files are parsed on a worker thread, and the hex view reads lazily.

### One pattern: `ProgressLine` (telemetry-ux)

- A determinate fill when the total is known and `received ≤ total`; otherwise an
  indeterminate sweep (a 30 % segment crossing in 1.2 s, by transform only; with
  reduced motion a still segment and the words `in progress`).
- **Colour:** fill `info`, track `infoContainer` - one ramp, 7.5:1. Never the teal
  `accent`, which means "you can press this". An error stops the line and puts the
  error in its place (`error`, with `!`); cancelling removes it and leaves muted text.
- **Size:** 4 px in rows, the strip, the chip and the status bar; 6 px in a viewer
  page; rounded ends.
- **Timing:** shown only after 400 ms; once shown, kept at least 500 ms; on success
  it fills to 100 % and fades out in 200 ms, unless a result line replaces it
  (`Saved · Show in folder`). Text and figures change at most twice a second.
- **Text** (`Type.caption`): verb, object, figures -
  `Reading events.log… 96 / 128 KiB · 42 KiB/s · about 1 s left`. Both sizes in the
  total's unit (`QLocale::formattedDataSize`). A percentage only in compact places
  (status bar, start card) and in the accessible value. The width is reserved with a
  `TextMetrics` of the widest string, so the layout does not jump as digits change,
  and the figures are tabular (`font.features: {"tnum": 1}`).
- **Rate:** an exponential moving average over about 2 s, shown only after 2 s and
  three pieces; never `0 B/s`.
- **Time left:** only when the whole is expected to take over 10 s and the rate is
  trusted; to 5 s under a minute, to whole minutes above; it changes only when the
  estimate moves by 10 % or more, and never counts up in small steps. Nothing for
  3 s: `waiting for the device…`.
- **A growing file:** once `received > size`, indeterminate, with
  `Reading events.log… 140 KiB (more than the listed 128 KiB: the file is growing)`;
  at the end `Saved 140 KiB. The device listed 128 KiB; the file grew while it was
  read.` The SDK's reader accepts a file that grows, so this is never an error.
- **Cancel:** a `Cancel` link at the right of every line. Esc never cancels a transfer.

### Where it shows

- **Connecting.** The chip carries the phase and the figures, with a 4 px line along
  its inside bottom edge: `Connecting…` (no figures) → `Reading descriptor…`
  (indeterminate until the size is known) → `Reading descriptor… 12 / 40 KiB` →
  with `· about 3 s left` past 10 s → `Checking descriptor…` if validation takes over
  400 ms → `Connected`, files only, or failed. The start card's clicked row shows
  `Reading descriptor… 30 %` with a 4 px line under it; the status bar keeps a plain
  `Connecting…`. Cancel is the header button. The figures come from the session's
  `descriptorReceived()` and `descriptorTotal()`.
- **The Device files strip:** `events.log  ████░░  96 / 128 KiB · 42 KiB/s · about 1 s
  left  Cancel`.
- **A viewer tab opening a file:** a loading block in the upper third,
  `Reading events.log… 40 / 128 KiB · about 3 s left`, a 6 px line 320 px wide and
  Cancel; the tab title gets a 2 px line along its bottom.
- **Parsing after the bytes arrived:** the same line restarts at 0 with its own verb,
  `Preparing the table… 45 %`; no percentage combines two phases. A table shows its
  first rows within about 100 ms with `3 400 rows so far`, sorting and filtering
  disabled until all rows are read. The descriptor viewer's figures read `—` until it
  is parsed; its Bytes tab works at once. Cancelling a parse keeps the bytes and offers
  Show as text and Show as hex.
- **Several at once:** one status-bar entry - the most important task, then a count:
  `Downloading events.log · 45 % · 2 more`, with an 80 px meter. Order: downloads the
  user started, then viewers opening, then the rest. No percentage averaged across
  tasks. Clicking opens an **Activity** popover listing every task with its line,
  Cancel and Show. Live refresh of `values.bin` is background work and never appears
  there: its toolbar says `Live · updated 12:04:41`, with a 2 px line only when one
  refresh takes over 400 ms.
- **Nothing modal.** Only the conflicting action is disabled, such as Reload while
  that file is being read.

### Accessibility

- Every bar is a real `ProgressBar`: `Accessible.name` is verb and object
  (`Downloading events.log`), the value through `value` and `to`, the description
  `96 of 128 kibibytes, about 1 second left`, updated at most twice a second;
  indeterminate reads `in progress`.
- Announced, politely and once (`Accessible.announce`): the start of a user's task expected to take over 10 s
  (`Downloading 3 files, about 40 seconds.`), its end (`events.log saved.`,
  `Download cancelled.`, or the error in words), and `Halfway` once for tasks over
  30 s. No periodic percentages. Connecting announces only its outcome.
- Focus never moves to a progress indicator; each Cancel follows its bar in the tab
  order.

### Who owns a reader (architect)

A file reader must outlive its request in flight. So the UX model owns its readers in
a container: when the user lets go - closing the dock or the tab - it calls
`cancel()`, and deletes the reader only once it has `finished()`, never from a QML
item's destruction.

## A device without a descriptor: files only

The owner's rule: the program always connects, and the device's files stay
navigable even when telemetry is impossible - mainly for debugging, for example a
typo in the descriptor's file name.

### Three outcomes of discovery

1. **Telemetry.** A valid descriptor; everything works, the files included.
2. **Files only.** The device answers Resource List correctly, but:
   - its list has no `/telemetry/descriptor.bin`;
   - the descriptor is there but rejected (size, version, truncation, fingerprint);
   - or a capability file does not match it.
   Telemetry is not available, and the connection stays open for the files.
3. **Failed.** The replies do not follow the protocol (malformed or garbage
   frames), or the device does not answer the first request. Once the framing is
   broken the stream cannot be trusted: the connection closes, with no files.

The SDK reports the outcome and its reason as an enum with detail; this program
writes the words, so they can be translated.

### How the SDK does it (architect)

- **One queue in both modes.** Files-only mode uses the same `DeviceClient` and
  request queue as telemetry, with a backend that accepts only Resource requests
  and an admission that needs a session but no descriptor. There is no second
  queue repeating its deadlines, cancel and drain.
- **The file API is written once**, against "a client that accepts Resource
  requests": the telemetry client when there is a descriptor, the files-only one
  when there is not.
- **The transport** stays open after a files-only discovery, accepts only Resource
  packets and refuses Encoded ones.
- When Encoded traffic exists, file requests share its queue; in files-only mode
  there is none. Two clients never share one transport.
- A device moves from files only to telemetry only through a new connection and
  discovery, never in place.

### How it looks (designer)

**Tone.** Files only is a **warning**, amber (`warningContainer`, `warning` text,
a `!` glyph): the link works and the files can be used. Red stays for "nothing
works". The words always say that telemetry is unavailable; colour never carries
it alone.

**Where it shows:**
- **Header:** the button reads Disconnect. The chip reads
  `! Files only: <short reason>` with a `Details` link, which brings the Watchlist
  dock forward and focuses the message card's heading. Window title:
  `<label> (files only) — Telemetry Client`.
- **Status bar:** `TCP · 192.168.1.10:5577 · files only`.
- **Watchlist dock:** a message card where the start card is, over any rows kept
  from an earlier connection (they return with telemetry):
  ```
  Telemetry is not available                                (heading)
  <the long reason; paths in the fixed font>
  <the typo hint, when there is one>                    Show it
  [Show device files]   Connect again
  ```
- **Device tree, Trend and Details** are not hidden, because that would rearrange
  the user's layout. Each shows one centred line: `Telemetry is not available on
  this device.` They have no buttons: the actions are in one place, the card.
  The Device menu's Watch items are disabled.
- **Device files** opens itself once per files-only connection, at its default
  place, as the current tab beside the Device tree. It does not take focus. If the
  user closes it, it stays closed until the next files-only connection.

**Wording.** Short forms go on the chip, long forms on the card and in the chip's
tooltip; all through `qsTr`.

| Reason | Chip | Card |
|---|---|---|
| No descriptor | `! Files only: no descriptor` | `The device answered, but its file list has no /telemetry/descriptor.bin, so this program cannot know its Fields, Commands and Services. You can still browse and download its files.` |
| Descriptor rejected | `! Files only: descriptor rejected` | `The device has /telemetry/descriptor.bin, but this program cannot use it: %1. You can still browse and download its files.` |
| Capability mismatch | `! Files only: capabilities do not match` | `The device's descriptor was read, but %1 does not match it, so this program cannot use the device safely. You can still browse and download its files.` |

`%1` of a rejected descriptor is one of: `it is empty`; `it is %1 bytes, more than
the %2 bytes this program accepts`; `it is version %1; this program reads version
%2`; `it ends early, at byte %1`; `its fingerprint does not match its content`. Of
a capability mismatch, the file concerned, such as `/telemetry/read-many.bin`.

**The typo hint**, with "no descriptor" only, at most three candidates, closest
first. A candidate is the same path in different case, a path within two edits of
`/telemetry/descriptor.bin`, or `descriptor.bin` in another folder.
- One: `Found /telemetry/descripter.bin. This program looks for
  /telemetry/descriptor.bin. Is the name mistyped in the firmware?`
- Several: `Found similar names: /telemetry/descripter.bin, /cfg/descriptor.bin.
  This program looks for /telemetry/descriptor.bin.`
- Paths are in the fixed font so their letters line up; the letters that differ may
  be underlined (underlined, not coloured only).

**Failed** keeps the red chip with Retry; the connection closes and there are no
files. A network failure never reads like a device that answered wrongly:

| Case | Chip | Card |
|---|---|---|
| Protocol violation | `Not a Telemetry device` | `Something answered at %1, but its replies do not follow the Telemetry protocol. Check the port, or the baud rate on a serial line.` |
| No reply to discovery | `Device did not reply` | `The connection to %1 opened, but the device did not answer the first request.` |
| Refused (as today) | `Nothing at %1` | — |
| Unreachable (as today) | `Can't reach %1` | — |

**Actions.**
- On the card: `Show device files` (primary), which raises the dock and focuses
  its list.
- On the card: `Connect again` (secondary), which disconnects and connects with
  the same settings, for the loop after reflashing.
- Inline links: `Show it` after a typo hint selects that file in Device files;
  `Download descriptor.bin…` after a rejected descriptor saves the file to inspect.
- The chip has only `Details`. There is no separate Retry in files-only mode;
  `Connect again` is that action.

**Recent.** A files-only connection is saved like any other - the address worked,
and the user comes back to it after the next flash. The row shows no outcome,
because the outcome belongs to that moment's firmware, not to the address.
Failed connections are not saved, as today.

**Accessibility.**
- Entering files only is announced once: `Connected. Telemetry is not available:
  no descriptor. Device files is open.` This uses `Accessible.announce` on Qt 6.8
  and later, and the status bar below that.
- When Connect was pressed from the keyboard, focus moves to `Show device files`,
  whose description is the long reason. That also keeps the next Enter from landing
  on Disconnect. After a mouse click, focus stays where it was.
- The card's heading is a real heading for screen readers. The other docks' lines
  are plain labels in reading order. `Details`, `Show it` and
  `Download descriptor.bin…` are links with 24 px targets and the focus frame.

## The SDK plan (architect, 11 November 2026)

What the code already allows:
- The device side accepts Resource and Encoded requests interleaved on one TCP
  stream. In Request mode its frame reader recognises an Encoded request by the
  first byte, `T`.
- A Resource reply has no identity, and the TCP framer needs the operation to size
  it. Any exchange timeout closes the connection, so a late reply can never be
  taken for the next one.
- `resource/protocol/Packets.hpp` already parses the List, Stat, Read and Write
  replies.

**File access goes through the client's one queue.** It is not a side channel on
`LinkTransport`, and it is not only in `ConnectionSession`, which would leave out the
static client, MCU clients and the command-line tool.
- `client::Packet` gains the reply it expects: Encoded (the default, so every
  existing backend is unchanged) or Resource with its operation.
- `LinkTransport::stage()` calls `framer.expect()` with it. The framer is always at
  a boundary there, because only one exchange is ever outstanding.
- A Resource reply is delivered with the staged session and request number; its
  position is its identity.
- The Encoded backend learns one more request family, Resource List, Stat, Read and
  Write, so the session, recovery and the one-outstanding rule stay shared. Write
  behaves like a Field write, an unknown outcome included.
- A file read is a driver without Qt that puts one Read at the cursor into the
  queue at a time. Polling waits only for one piece. Progress is the cursor against
  the size from Stat. Cancel stops at the next piece; a piece already sent completes
  or times out.
- `ConnectionSession` gets a thin Qt API over it.

**Formats** are first an SDK table of the system paths with their codecs, plus the
documented conventions above. Later, once formats are versioned, an optional
index file that the device's file system generates from the format given at
registration. The index stays outside the Descriptor, so the structural
type model gains no metadata. A format field in Stat or List is rejected: it would
change the wire for every deployed device and put presentation into the protocol.

**Slices:**

| Slice | What | Where |
|---|---|---|
| F-1 | Read-only file access: List, Stat and Read through the queue, with progress and cancel | SDK |
| F-2 | The Device files panel and dock, downloads, the text and hex viewers | UX, this repository |
| F-3 | The system formats with their codecs and viewers (the descriptor, CSV tables); the "Device file conventions" document in the SDK | SDK, UX |
| F-4 | Write (upload), behind "Allow changes" | SDK, UX, this repository |

F-1 is tested over real TCP against the demo device:
- Encoded, Resource and Encoded again, switching at frame boundaries.
- The Watchlist's ReadMany values still arriving during a read of many pieces.
- Cancel between pieces, and a timeout during a piece counting as a lost
  connection.
- File sizes 0, 1, one piece and one byte either side of it, and several MB.
- The link transport's trace golden still identical for traffic without files.

## Where the files go, and the device's identity (11 November 2026)

The folder policy in this historical checkpoint is superseded by
[project-owned storage](PROJECTS.md#where-things-live). The identity convention
below still determines each device's subfolder inside `project/devices/`.

The owner asked for files to stay beside the program, not in Documents, and for a
device's folder to be named after the device rather than the connection.

**The folder.** Files are kept in `Device files\` beside the program; when that
folder cannot be written (an installed copy), in the user's local application data
folder. **Device → Show downloaded files** opens it.

**The identity file** (SDK, `wire/IdentityWire.hpp`). A connection label names the
transport, not the unit: one device over TCP and over serial got two folders, and
two identical boards on one address shared one. A device therefore serves
`/telemetry/identity.bin`:
- **id:** unique to the unit and never changing (the MCU's unique ID or a serial
  number from production), `[A-Za-z0-9._-]`, at most 64 bytes, so it is safe in a
  folder name. The user does not edit it: two units with the same id would write
  into one folder.
- **name:** what the user calls the device; may be empty, may change.
- **model and firmware:** optional, for people.

The file is binary like the other `/telemetry/` files: `TID1`, version, flags,
size, a text count, then length-prefixed UTF-8 texts; at most 512 bytes, so one
READ returns it. A later version may add texts; a reader skips them. The writer and
the reader share one header, so the device, the Qt program and the web pages agree.
The device's provider is `IdentityFile` (`integration/telemetry/v3/`); the
application adds it after its profile's files. It is read-only: renaming from the
program needs a write path (F-4) and is a later slice.

The descriptor cannot carry the identity: it is the same for every unit of one
firmware, and a files-only device has none.

**The session reads it** once a connection is ready or files only, never as a
condition of either: `identityState` is Absent (not listed), Reading (already when
`ready` turns true), Known (`deviceId`, `deviceName`, `deviceModel`,
`deviceFirmware`) or Unreadable (`identityProblem` says why). Disconnecting forgets
it.

**The folder from it** is `<name> [<id>]`, the name cleaned like any device path
and cut to 32 characters, or `<id>` alone when the name is empty. The folder is
found by its `[<id>]` suffix, so a renamed device keeps its folder; it is renamed
when no open file or transfer uses it. Without an identity the connection label
names the folder in plain text (`TCP 192.168.1.10 port 5577`).

## The hex editor (designer, revised against established tools)

Compared with HxD, ImHex, 010 Editor, Hex Fiend, the VS Code Hex Editor, Okteta and
Wireshark; patterns and interaction are taken, never their look.

- **Anatomy:** offset gutter (hex or decimal, toggled by its heading), byte columns
  with a gap after every 8, a text column; 8, 16 or 32 bytes a row by width; `00`
  dimmed; a status line `Offset 0x0001F4 (500) · Selected 16 bytes … · Read-only`.
- **Cursor and selection** in both panes; Shift extends; Tab goes hex → text → out.
- **Inspector** (side panel from 950 px, else a bottom line): int and uint 8-64,
  float32/64, bits, UTF-8, time_t, with a little/big-endian switch. Exact 64-bit
  values, so it is C++, not JavaScript.
- **Go to** (Ctrl+G: `0x1F4`, `500`, `+16`, `end-16`), **select a block**
  (Ctrl+E), **Find** (Ctrl+F: text, hex, integer, float; F3 next), **Copy as**
  (Ctrl+Shift+C: hex, compact hex, text, C array, Base64, offset).
- **Editing (H-2):** off until **Edit**; overwrite only, since a device file has a
  fixed size; a modified byte is shown three ways (warning colour, underline, a dot
  on its row); undo and redo; Replace (Ctrl+H); Save, Save as, Discard, Restore the
  device's version; guards on close, Reload and quit. Three layers are shown: the
  device's bytes as read, the local copy, the unsaved edits. **Write to device**
  (F-4) re-stats the file first and asks with the byte count that differs.
- **Built as** one painted C++ item (`QQuickPaintedItem`) over the bytes, drawing
  only the visible rows: a 64 MiB file is 4 M rows, which delegates cannot carry.
  The edit buffer is a working copy with the modified ranges and a `QUndoStack`.
  Find-next is synchronous; find-all runs on the thread pool over a shared snapshot.
- New Theme roles: `selectionFill` and `regionTint`.

## Codec views (designer and architect)

- **Every file:** Hex, Text when it is text, **Save as** and **Open in another
  program**. A file whose format has a codec also has the codec's view, offered
  first. CSV becomes a codec like the others.
- **Regions:** a codec describes the parts of the file (offset, length, name,
  kind). The hex view tints and names them; selecting a node in the codec's view
  selects its bytes and the cursor in the bytes highlights the node, as Wireshark
  links its details and bytes. Hex gains a Structure table; a codec's view gains a
  Bytes pane.
- **Findings, not one error:** a codec reports notes, warnings and errors with
  their offsets, shows what it parsed up to a failure, and falls back to Text or
  Hex only when nothing parsed.
- **Registry:** a codec declares its formats and how sure a match is (path,
  signature, format); the most certain match wins, then the order of registration.
  The owner asked that a file be bound by its place and name as well as its
  content: a codec names the paths it reads (`/telemetry/descriptor.bin`,
  `/logs/*.csv`) and the signature it expects (`TDS3`, `TID1`). Both agreeing is
  the surest match; a signature alone still opens a file that was renamed or
  moved; a path alone is tried, and a failed parse says why and falls back.
  Downloads keep the device's folders, so a file opened from disk has the same
  place under its device's folder.
- **A companion file** (the descriptor that `values.bin` needs) is looked for by
  place and name first - `telemetry/descriptor.bin` in the same device's folder -
  and accepted only when its fingerprint is the one `values.bin` names; otherwise
  any descriptor with that fingerprint. A descriptor with another fingerprint is
  never used.
  Parsing that defines a format lives in the SDK without Qt; the views and their
  models in telemetry-ux; a program may register codecs of its own. `values.bin`
  needs a context that finds a descriptor by fingerprint.
- **The descriptor and `values.bin` as one expandable tree** (the owner, 11 November
  2026): category → group → endpoint → members. Structs expand into their
  members; arrays read `f32[8]` and expand into their elements. `values.bin` adds
  a Value column to the same tree, decoded with the descriptor of its fingerprint.
  - **Live** re-reads it every N ms and updates in place.
  - **Hold** freezes what is shown, as on an oscilloscope, and says since when.
  - **Copy:** any node, a subtree or the whole tree, as indented text, JSON or
    TSV, besides Copy path and Copy value.
  - The owner asked for all of it in V-1. The designer's layout:
    - **Columns:** `Name | Value | Type`, with Access in the row's tooltip.
      Values are in the fixed font, numbers right-aligned, an enum as `Running (2)`.
    - **Rows:** a struct's row summarises its members on one line; an array
      loads its elements 128 at a time.
    - **Live** never overlaps reads: the next read starts only after the
      previous one has read the whole file (the owner).
      - **Fastest preset:** "as fast as it reads": the next read starts when the
        previous one ends, and at least 200 ms after the previous one started.
      - **The other presets** (0.5, 1, 2, 5 and 10 s) count from the end of
        the previous read.
      - **The status line** shows the rate actually reached and how long the last
        read took (`every 1 s · last read took 640 ms`).
    - **Hold** (the `H` key) freezes only what is shown. Live keeps reading, the
      status counts `18 values changed since the hold`, Copy copies the held
      snapshot, and releasing shows the latest at once. Hold needs Live on; Live
      off is the real pause. Trend's "Pause view" becomes Hold too.
    - **Copy as** Text (indented), JSON (64-bit as strings, enums as codes,
      unavailable as null) or TSV (`path type value`); Ctrl+C is a leaf's value
      or a container's subtree; the whole tree from `⋯`; 1 MiB at most.
      - A changed cell fades from `infoContainer` over 400 ms, or keeps a
        static `•` under 1 s or with reduced motion; the status line counts the
        changes.
      - A failed read keeps the values and says when.
      - A disconnect pauses Live until the same device is back; a changed
        fingerprint stops it.
    - **Decoding** happens only with a descriptor of the same fingerprint,
      through `Decode with ▸` (non-matching ones listed disabled with the reason);
      otherwise Hex.
    - **Value states:** `unavailable`, `not readable`, and `! not decoded` as findings.
    - **Bytes:** a Bytes pane linked to the rows; the selection is kept by path
      across snapshots.
    - **Copy:** value (Ctrl+C), path, row, and the subtree as Text, JSON (64-bit
      as strings) or CSV.
    - **Later:** Live and Difference columns, Changed only, sparklines, a Trend
      series from values.bin.
- **Views planned:** the descriptor tree with its fingerprint, find and Watch; Text
  with line numbers and wrap; CSV with sort and filter; the capability files as
  findings; later `values.bin` with live comparison, identity, JSON, images, and
  the demo capture as a waveform.

## Menus instead of buttons (designer)

The owner asked for a context menu as in Windows Explorer instead of rows of
buttons.
- **Double-click or Enter opens** a file. Right-click, the Menu key and Shift+F10
  open the menu: **Open** (bold, first), Open with ▸ (the codec, Table, Text, Hex,
  Another program), Download…, Copy path, Copy name, Add to the selection or
  Remove from the selection (a verb, never a check mark), Properties. On a
  folder: Expand, Download folder…, Select the files in *logs*, Copy path; on a
  selection of two or more: Download N selected files… (saying how many cannot
  be read), Select none, Copy paths; on empty space: Refresh, Download all…,
  Select all files. A right click on a file outside the selection selects that
  file first, as in a file explorer; a folder's leaves the selection as it is.
- **Properties** stands beside the row it describes, never over it: under the
  row, or above it with its bottom 4 px over the row's top, placed from its own
  size once it has laid out the file; a row cut by an edge or scrolled away is
  brought to the middle of the list first.
- **An Open's row in Transfers** leaves by itself once the file is shown - the
  tab says it all - unless it ends with a note (the device's bytes not kept) or
  fails.
- **A Viewer tab** has a × and the menu Close, Close others, Close tabs to the
  right, Close all, Reload, Save as…, Copy path, Show in folder, Open in another
  program. The Viewer's `⋯` holds the same file actions and the view's options.
- **Left as buttons:** Refresh and Download in the panel; the mode switch, Find
  and `⋯` in the Viewer; Edit from H-2.
- A disabled item keeps its text and says why in brackets, for example
  `Open (not readable)`. Esc returns focus to the row or tab.

## The lifecycle of a device's files (FL-1, 15 November 2026)

The owner, 15 November 2026: "don't hide these icons" (the Files explorer's
section buttons), and "I can edit a file, e.g. the descriptor, and save it - the
lifecycle is unclear, stored locally or not? When I changed the descriptor and
wrote it I saw an error that the descriptor is wrong - think the full lifecycle
through". The architect traced what happens to a file in the code; the designer
gave the words. There are two places only, **the device** and **the project**.

### The Files explorer's buttons (FL-1a)

- **Always shown.** The buttons of both sections' headers - Project settings…,
  Show the project folder, Refresh project files; Download the selected device
  files…, Refresh the device's file list - are shown at all times. Before, they
  appeared only while the pointer was over the header or the keyboard was in it,
  so nothing said they were there. While a file is imported into the project,
  the Project header shows Cancel in their place, as before.
- **A disabled button says why**, in brackets after its name in its tooltip, and
  to a screen reader as its description (`IconToolButton.disabledReason` in
  telemetry-ux; a disabled control still gets hover in Qt 6, so no extra hover
  item is needed):
  - Project settings…, Show the project folder, Refresh project files: `(no
    project open)` - "Show the project folder (no project open)".
  - Download the selected device files…: `(not connected)`, `(reading the file
    list)` while the list is made again, `(select a file first)`, `(the device
    lets none of these be read)` for a selection, and `(not readable)` for the
    current file alone when nothing is selected - the words the file's own menu
    uses.
  - Refresh the device's file list: `(not connected)`, `(reading the file
    list)`.
- Checked by `telemetry-qt-client-checks --file-lifecycle-check` (in
  `tests/run_all.py`): every button shown with the pointer away from the header,
  each disabled one's reason, the tooltip on hover with the reason in brackets,
  the description, and the reasons changing as a project opens, the emulated
  device connects and files are chosen.

### A descriptor that cannot be read, and values.bin beside it (FL-1b)

What the architect found (verified in the code, 15 November 2026): editing is
hex-only and in memory, for every file; Save writes the copy in the project
only, then decodes it again. A hex edit of the descriptor breaks its FNV-1a
fingerprint, which the SDK's parser checks over every byte, so the saved copy
no longer reads - the error the owner saw. The live session is unaffected: it
keeps the bytes it read at connect. The descriptor is never written to the
device (`TelemetryFiles::write`, `DeviceFileTransfers::upload` and the SDK refuse it).

- **The reason in words**, the same list as the files-only card's above
  (`DescriptorContent::check` and `phrase` in telemetry-ux): `it is empty`;
  `it is N bytes, more than the 4194304 bytes this program accepts`; `it is
  version N; this program reads version 3`; `it ends early, at byte N`; `its
  fingerprint does not match its content`; otherwise `its bytes are not laid out
  as a descriptor (at byte N)`, with the byte only where the header shows it.
  No status numbers: "not a descriptor this program reads (status 1, error 3)"
  is gone.
- **In the viewer**, over the bytes: "This descriptor cannot be read: its
  fingerprint does not match its content, so it was changed after it was built.
  It is shown as Hex." - the designer's words; "It is shown as Text." for an
  empty file, which reads as text.
- **values.bin** never waits for a broken neighbour: the descriptor beside it
  is taken only when it reads, then the connected device's of the same
  fingerprint, then one in a device's folder that reads. With none it says
  "values.bin cannot be decoded: telemetry/descriptor.bin beside it cannot be
  read." where it otherwise says that no descriptor with this fingerprint was
  found. The designer's alternative, a [Decode with the connected device's
  descriptor] button, is not needed: the connected device's descriptor is used
  by itself whenever its fingerprint is the file's, and never otherwise.
- The files-only card still shows the SDK's own English sentence
  (`ConnectionSession::limitationText`); giving it these words needs the
  rejected descriptor's bytes from the SDK, which this slice does not change.
- Checked by telemetry-ux `device_files` (every phrase, the viewer's sentence,
  values.bin with and without a descriptor in the context) and by
  `--file-lifecycle-check`: a descriptor copy changed on disk and read again
  shows the sentence, and values.bin beside it is read with the connected
  device's descriptor.

### The connection's own files are read-only here (FL-1c)

- **Which:** the six files the SDK names as the protocol's
  (`ConnectionSession::protocolFile`): `/telemetry/descriptor.bin`,
  `values.bin`, `identity.bin`, `session.bin`, `read-many.bin` and `batch.bin`.
  A copy opened from the device - in the device's folder in the project - is
  not edited in the Viewer. Write to the device was already off for them
  (F-5).
- **Why, in the designer's words** (`FileContent.readOnlyReason`, given by the
  client through `OpenFiles::setReadOnlyLookup`):
  - descriptor: "Read-only: the device's firmware makes descriptor.bin. To
    change its bytes, save a copy outside the device's folder."
  - identity: "Read-only: identity.bin holds the device's name. Use Device ›
    Rename the device…"
  - the others: "Read-only: values.bin is one of the connection's own files."
- **Where it shows:** the toolbar's Edit pictogram is off, the reason in
  brackets in its tooltip; Edit › Edit the bytes, Paste over the bytes and
  Replace… read "(read-only)" and are off, as are the hex grid's own menu items;
  Ctrl+H opens Find with the reason; the hex state line says "Read-only", the
  reason on hover. Save as… (Save a copy as… since FL-1e) stays: a copy saved
  outside the device's folder and opened from the Project tree is an ordinary
  file, editable, and a failing parse there only warns.
- **A broken copy offers its way back.** When a codec cannot read a file, the
  viewer follows the reason with [Restore the device's version] - while the
  device's bytes as read are known and differ - and [Read again from the
  device] while connected. Restore asks first, then puts every byte back as
  one step to undo; Save writes it in the project and the copy reads again.
  Restore, Save and Undo stay on for a read-only file: they mend it.
- Checked by telemetry-ux `device_files` (the lookup, editing refused, Restore
  and Save on a read-only copy, the toolbar's reason, the links) and by
  `--file-lifecycle-check`: the descriptor's reason, the toolbar's Edit off
  with it, the three Edit menu items "(read-only)", editing refused, the broken
  copy restored through its link and saved until it reads, identity.bin's and
  values.bin's reasons, and settings.csv still editable.

### The device's file beside a copy saved in the project (FL-1d)

Opening a device's file, or reading it again (Reload, the tab's menu, the broken copy's [Read again from the device]), reads
it into the project's copy at `devices/<Name [id]>/<path>`. A copy that was changed is a person's own, and is never read over
by that. **Since 1.7.0 nothing is asked:** the device's file opens in a tab of its own beside it, *device, 12:10* and *your
copy*, with *Open your copy* and *Replace your copy…* in a line over it that says how much is different. Until 1.6.0 a
question came first, and its first button did the same.

```
Replace your copy of settings.csv?
3 bytes of it were changed, last at 12:10. The changes will be lost.
        [Replace]  [Cancel]
```

- **It is asked when *Replace your copy…* is pressed**, and only there. **Cancel** has the keyboard and changes nothing. The
  answer holds for the copy as it stands in the question; one that was changed since is asked about once more.
- **Changed** is a copy that differs from the device's bytes as read (its `.device-bytes` record), one whose device's bytes are
  not known, and one with edits that are not saved. A copy that is the same as the device's bytes is read again in its own tab.
- **The device's file** lies in `device versions/latest/`; one that was another version is kept under the time it was read.
- **What a person wrote to the device, which has another one now**, for it forgot it at its restart, lies in `your versions/<time>/`. It is a person's, so its
  tab says *yours* and never *device*. *Make it your copy* in its line (not released yet) puts it back, as an edit that Undo takes away again.
- **Which of the two is written:** the copy. *Write your copy to the device…*, and the question names it so; the tab of the
  device's own file has no *Write to the device…*, and its button says to open the copy. What a colleague changed on the
  device since the copy was read stops the write and is said, until *Write anyway*.
- **A device that does not say which one it is** has its copies under its address, `devices/Serial COM6`: an address, and no
  device. Two boards that change places there share the folder. A folder for each connection would bury a person's copies, so
  it is said instead, by `files.factsOf(copy).unsure`: in the question before a write, in the line where the device's file
  opens beside the copy, in the question after a write that was stopped, and in the
  Log, which does not take another description for another firmware of the same device. What is compared before a write is the
  device's file now with what the copy was read from, as ever; so a write between two boards whose files are the same is held up
  by the question alone.
- *Open with another program* hands over the copy, from either tab.
- **Save looks at the bytes on the disk first.** What another program, or a download, wrote there since the copy was read is replaced only by a person who
  says so (`FileViewer`'s question; `FileContent.save()` refuses, `saveOver()` goes on). Where saving is a step of something else, a write to the device or
  a question about unsaved edits, that is stopped with the reason.
- **Discard drops the edits of the files its question named** (`UnsavedChangesDialog.askAll()`): the Viewer can be a window of its own, and there a person can
  type on while the main window asks. Whoever has edits by then is asked about next.
- Checked by telemetry-ux `device_files` (`copyState`) and `qml_files` (`panel-copies`, `panel-whose`, `not-written` and every
  order of two events around a changed copy), and here by `--file-lifecycle-check`, `--file-questions-check` and
  `--viewer-tabs-check`.

### Writing to the device, as the library has it

Until 1.10.0 this window had a machine of its own for it, `WriteToDevice.qml`. It stands on the library's now, as a program of one's own does: one way of writing in both. Each point that it had, and how it is today:

| Until 1.10.0 | Now, not released yet |
| --- | --- |
| *Write to the device…* on the toolbar, in the menu File and of a tab, grey with its reason | the same. Where this window has a way out the reason says it, as before: *Connect to write*, *Read-only: press Read-only in the header…*, *use Device › Rename the device…*, *open your copy*, *connect to it*. The others are the library's words now |
| it asks each time, Cancel has the keys | the same, and says what is different by its values where it can, "limit: 21.5 on the device, 23 in your copy" |
| edits are saved first; *Edit* and Live stop; the first Ctrl+Z says that the device keeps what was written | the same, in every program now |
| the device's file is another by now: *Open the device's version*, *Write anyway* | the same, as *Open the device's file* |
| stopped part way: *Write again* | and *Put back what it had*: what the device had is kept in `device versions/<time>/` before the first byte goes |
| questions come one at a time, each about its own file | the same |
| a question whose connection or project is gone stays and offers nothing | it goes with the connection. What is not settled stays in Problems, on its row in Transfers and in a line over the file, with its ways on: when the same device is back, and from another project too, where the copy stays in its own and what the device had can go back |
| one that was not written at all: a window with the reason | the reason in those three places; what could not even begin is said where it was pressed: over the file in the tabs, and of Problems and Transfers at the foot of the window and in the Log, the tabs too where they are on show. Of a copy of another project the foot says its name, and the Log both folders |
| locked while it is asked: the button is grey and says the way; what is being written ends | the same |
| *Write anyway*, *Write again* on a row of Transfers, *Try again* in Problems: at one press | each asks first (ROADMAP SH-3). In Problems the link says what it does, *Write again…* |
| after a cut nobody knows what the device has | once the same device is there again, by its ID, its file is read and that is said: your copy, as it was before, part of each, or something else. After a break the file is read again by itself only when nothing is polled or recorded, the values beside the Device tree among it; otherwise press *Check it* |
| the window waits for a write before it closes, or cuts it, as one chooses; Transfers comes forward with a write | the same, and still this window's |

Checked by telemetry-ux `qml_files` (`write…`, `look…`, `panel-write`, `panel-asks-alone`), and here by `--write-questions-check`, `--close-during-write-check`, `--viewer-tabs-check`, `--files-check` and `--log-and-problems-check`.

### The state line, the marks and one document (FL-1e)

Two places only, the device and the project, said everywhere in those words.

- **The Viewer's footer** says first how the project's copy stands with the
  device's file, then its size, format and path (`FileViewer.stateText` in
  telemetry-ux, the designer's words):
  - "Same as the device's · read 12:04" - with the date when not today;
  - "Saved in the project · 3 bytes differ from the device's", in the info
    colour of the hex view's device layer; it is about the copy as saved, so an
    edit not saved leaves it - the tab's `●` and the hex state line say those;
  - "Written 12:10 · read back the same", or in the warning colour "Written
    12:10 · 1 byte reads back different", until the copy is saved again;
  - "! The device's file changed after 12:04", in the warning colour, when a
    write found it so, or the connected device gave another descriptor;
  - "The device's bytes are not known", muted;
  - "Read-only · made by the device's firmware" for the descriptor,
    "· holds the device's name" for identity.bin, "· one of the connection's
    own files" for the others - the copy the same as the device's; a broken
    or different one says that instead;
  - each followed by "· not connected" while the copy's device is not the one
    connected. A file of the project alone has no state: size, format and path.

  On hover: the copy's path in the project, the device's path, when the
  device's bytes were read (or written and read back), and when the copy was
  saved. A change of the state is announced to a screen reader
  (`Accessible.announce`), so a save, a read or a write is heard; the first
  state of a file is not.
- **The words.** File › Save on this computer (Ctrl+S), its pictogram "Save
  settings.csv on this computer. The device's file is unchanged."; File › Read
  again from the device (Ctrl+R; was Reload), "(not connected)" when it cannot,
  shown for a device's file only, as Write to the device is; File › Save a
  copy as… (Ctrl+Shift+S), which writes what the tab shows, edits not saved
  included - it replaces both Save as… and Save the edited bytes as…, in the
  File menu and the tab's menu. The state line reads "Changed on this computer
  · 1 byte differs from the device's"; of a device's file and one of the
  project of the same name the tab says "device" on the one and the folder on
  the other; the Write question says "Your edits are saved on this computer
  first."; the rename "Its folder in the project is now …". "Project" stays
  where the project itself is meant.
- **The marks.** A `≠` after the name, in the info colour, on the Device
  tree's row of a file whose copy in the project is saved differently from the
  device's bytes as read, and on that copy's row in the Project tree
  (`DeviceFilesModel.copyFolder` and `copyDiffers` in telemetry-ux;
  `ProjectFilesModel`'s `deviceDiffers` here). On hover: "The project's copy
  differs from this file as read at 12:04: 3 bytes. Open it to write or
  restore." - the Project tree's "This copy differs from the device's file as
  read at 12:04: …". In the spoken name: ", the project's copy differs" and
  ", differs from the device's". The comparison is kept until the copy or a
  record changes (`DeviceBytes::compare`), and the trees are told when a copy
  is saved or a transfer ends.
- **`.device-bytes` is hidden** in the Project tree, wherever a device's folder
  keeps it: it is the program's record of the device's bytes, not a file to
  open.
- **One document from either tree.** A copy opened from the Project tree is the
  device's file its record names (`DeviceFileTransfers::devicePathOf`): the
  same tab as from the Device tree, read-only for the connection's own files,
  with its state, Restore, Read again and Write. Documents restored with a
  project take the same path. Read again and Write act only for a copy in the
  connected device's folder: a copy of another device's file says "not
  connected" and "This copy is another device's: connect to it to write".
- Checked by telemetry-ux `device_files` (the comparison, the facts and every
  state of the line with its colour, the announcement, the menus, the Device
  tree's mark) and by `--file-lifecycle-check`: the state line read and saved,
  the menus' words, the Save pictogram's words, both trees' marks with their
  words, `.device-bytes` not in the Project tree, the open tab found from the
  Project tree and the copy opened from it as the device's file, and the
  descriptor's "Read-only · made by the device's firmware".

### The device's firmware changed (FL-1f)

A device whose firmware changed gives another descriptor at connect. The
project's copy of the earlier one, read before, is the device's bytes as read
then, so reading the device's file would replace it without a question.

- **On connect**, the copy's fingerprint (its header's) is compared with the
  connected device's. When they differ, the copy is kept as a device version:
  copied with its record to `device versions/<time>/telemetry/descriptor.bin`
  in the device's folder - once for each fingerprint, so connecting again does
  not keep it twice - and the Log says "The project's descriptor is not the
  connected device's (3f2a… against 9b10…): the firmware changed. It is kept as
  a device version in devices/…/descriptor.bin." The copy itself is left as it
  is (`DeviceFileTransfers::keepOtherDescriptor` in telemetry-ux).
- **In the Viewer**, a descriptor from a device whose fingerprint is not the
  connected device's - the old copy, or the version - shows the designer's
  banner over its view: "This descriptor is not the connected device's (3f2a…
  against 9b10…)", the first four digits of each, the whole fingerprints on
  hover, with Read again from the device. The old copy's state line says "! The
  device's file changed after 12:04". Read again replaces it with the device's
  descriptor, without a question, and the banner goes. The version stays
  read-only, as the device's descriptor.
- **A download is checked** against the descriptor read at connect, as the
  static generators need: one of another fingerprint is kept as downloaded and
  its row ends "… · its fingerprint 0x… is not the one read at connect (0x…):
  connect again", and stays.
- Checked by telemetry-ux `device_files` (the version kept with its record,
  once for a fingerprint, nothing for the connected device's own or a file
  that is not a descriptor; the download's note; the banner and its going) and
  by `--file-lifecycle-check`: the device disconnected, the project's copy
  made an earlier firmware's descriptor as read an hour ago, the device
  connected again; the Log's line, the version with its record, the copy left
  as it is, the copy opened from the Project tree with the banner and "! The
  device's file changed after …", Read again through the banner without a
  question, and the version opened read-only with the banner.

## What a person can do with files, and what holds it

Walked in the client of 1.7.0, 27 December 2026, before the Viewer's own tabs left it. **ux** is `tests/device_files` and `tests/qml_files` of telemetry-ux; the rest are options of `telemetry-qt-client-checks`, whose
lines carry these numbers in `--viewer-tabs-check`.

| # | What | Held by |
| --- | --- | --- |
| 1 | The device's list: a tree by its paths, read at every connection; why there is none, with *Try again* | ux, `files`, `files-only` |
| 2 | Choosing: click, Ctrl, Shift, arrows, Space, Ctrl+A, Esc | ux |
| 3 | Double click or Enter opens; Enter on several opens them all | ux, `file-questions` |
| 4 | Menus on a file, a folder, a selection, empty space | ux, `row-menus` |
| 5 | Download: one through a save dialog, several into a folder; the place is offered again | `window-words`, `file-questions` |
| 6 | Copy path, Copy name, Properties, Refresh | ux, `files` |
| 7 | Columns resized, moved, hidden | ux |
| 8 | `≠` on a changed copy in both trees | `file-lifecycle` |
| 9 | The sections Project and Device; how they share the height is kept with the project | `file-lifecycle`, `viewer-tabs` |
| 10, 11, 12 | The project's tree follows the disk; open, copy the path, show in its folder; a file from outside is copied in | `project` |
| 13 | Without a project it is asked for first, and what was asked for goes on then | `project`, `file-questions`, `viewer-tabs` |
| 14 | A tab for each file, the same from either tree; two of one name say whose they are; ● not saved, ↑ on its way | `viewer-tabs` |
| 15 | Close: ×, middle button, menu, Ctrl+W, Ctrl+Shift+W; Ctrl+Tab goes on by one, from everywhere | `viewer-tabs` |
| 16, 17 | Descriptor, Values with Live, Capability, Modbus map, JSON, Table, Text, Hex; Find, Go to, sort, filter, F8 | ux, `files` |
| 18 | A row of a decoded file leads to its value | `endpoint-requests` |
| 19 | Edit, Undo, Paste, Replace, Save, Save a copy as… | ux, `files`, `viewer-tabs` |
| 20 | Discard the changes, Restore the device's version: each asks | `files`, `file-lifecycle`, `viewer-tabs` |
| 21 | How the copy stands; one that another program changed is shown as it is | `file-lifecycle`, `viewer-tabs` |
| 22 | Read again, Copy path, Copy local path, Show in folder, Open in another program | `viewer-tabs`, `project-data` |
| 23 | The connection's own files are read-only and say why; one that cannot be read says why | `file-lifecycle` |
| 24, 25 | Write to the device: why not now, the question, the ends that ask | `write-questions`, `close-during-write`, `viewer-tabs` |
| 26 | Transfers: Cancel, Cancel all, Try again, Write anyway, which asks now, Clear finished, Show in folder | ux, `viewer-tabs` |
| 27 | The status bar names the running one; a press shows Transfers | `viewer-tabs` |
| 28 | Reading over a changed copy asks. **Since 1.7.0:** the device's file opens beside it and nothing is asked; *Replace your copy…* asks | ux, `file-lifecycle`, `file-questions`, `viewer-tabs` |
| 29 | Edits not saved: Save, Discard, Cancel, at closing a tab, another project, the window's end | `viewer-tabs`, `project-close`, `close-together` |
| 30 | The window closed during a write | `close-during-write`, `close-together` |
| 31 | Copies in `devices/<name> [<id>]/`, the device's bytes beside them | ux, `file-lifecycle` |
| 32 | Another firmware: the old descriptor is kept once | `file-lifecycle` |
| 33 | The project keeps the open tabs and the view of each; one of 1.6.0 opens as it was | `project-presentation`, `viewer-tabs` |
| 34 | Device › Show downloaded files | `viewer-tabs` |
| 35 | Problems and Log: a failed transfer, a refused download, the firmware | `log-and-problems`, `window-words`, `file-lifecycle` |
| 36 | A device with files and no description | `files-only` |
| 37 | **Not released yet:** *Earlier versions…* of a file, and *Make it your copy* | ux |
| 38 | **Not released yet:** what a cut has left on the device, read again; *Put back what it had* | ux, `write-questions` |

**Only in real windows**, for no check sees them: the desktop's own dialogs (5, 12, 19), what *Show in folder* and *Open in another program* open (22, 26, 34), the tips under the pointer, the keys of menus (4, 22) that open
as windows of their own, a Viewer dragged out and back (15), and a screen reader.

## Slices from here

| Slice | What |
|---|---|
| I-1 | The identity file in the SDK, read by the session; the emulated device serves one; the folder named from it; the device's name in the header chip and the window title. Follow-up, done (telemetry-sdk #74): `decodeIdentity` in the SDK's `web/telemetry.js`, checked against the same bytes as the C++ test (`tests/device_files/IdentityGolden.hpp`), every refusal in the C++ reader's words |
| H-1 | The hex view: anatomy, cursor and selection, inspector, Go to, select block, Find, Copy as, regions drawn |
| V-1 | One anatomy for every view, the Find bar, the menus; codecs with regions and findings, linked selection; the descriptor, Text, CSV and capability views. In five parts: |
| V-1a | Done: the context menus of the files, the tabs and the Viewer, Properties, the clipboard |
| V-1b | Done: codecs that match by place, signature or format; the Descriptor view - its fingerprint, the endpoint tree, Find, Copy as Text, JSON or TSV, the header's regions in Hex. Find filters a tree built once (a proxy), so no row the view points at is ever freed |
| V-1c | `values.bin`: the SDK's `values_reader` reads it against the descriptor it names; the Values view shows every Field with its value, read against the descriptor beside the file, the connected device's, or one the user chooses - only with its fingerprint; Live re-reads it into memory (never two reads at once; as fast as it reads with 200 ms between starts, or 0.5 to 10 s after the last read); Hold; changed values marked; Copy as Text, JSON or TSV; the emulated device serves it |
| V-1d | Text with line numbers, wrap, Find and Go to line; CSV with headings, sort and filter; one Find bar for every view |
| V-1e | Done: JSON as a tree - read from the text, so keys keep the file's order and Copy gives a value exactly as written; folded at first, members made when opened and 256 at a time; Find by name, path or value with the same bounds as the other trees (two million values looked at: all of a 10 MB file); a broken file says its line and column and stays text; `*.json`, or a guess for a name without an extension that begins with `{` or `[` (a weaker match than a name: a guess that fails stays text and says nothing). Measured: 10.5 MB opens in about 135 ms, a value nine tenths in is found in about 430 ms; one at the very end of an array of 160 000 lies past the 100 000 rows a find may make, and the find says it stopped short. The capability records `read-many.bin` (TRM1) and `batch.bin` (TBM1) through the SDK's own parsers: items in a request, request and reply sizes against the protocol's, the session they hold for, the descriptor they bind to (the connected device's, or another in the warning colour), their regions in Hex. `session.bin` is the client's to write and is not read |
| V-1f | Done (the owner, 12 November 2026: "the tree closed by default and everything loaded lazily", files up to 10 MB): the Descriptor and Values trees open folded, with only their categories or groups; a struct's members are made when its row is first opened, an array's elements 256 at a time behind a "Show 256 more of N" row (click, Enter or Space). Find looks through the parsed descriptor and the shown snapshot, not the rows made so far, and makes the way to what it finds; Copy writes what is not opened from the same data, and under Find only what is shown. Live formats only the rows that exist; a Field is marked changed by its bytes, so a change past a folded summary still shows, and a folded group says how many of its Fields changed ("4 Fields · 1 changed"). Bounds keep a large file quick and are said when reached: Find looks at 500 000 members or values, opens 10 000 matches and makes 100 000 rows on the way (inside one long array too), then shows "N+ matches · narrow the search" with the bounds on hover; Copy writes 500 000 rows, ends with a line saying the rest was not copied, and the view says so too. Find waits 200 ms after typing. Measured (Release): a descriptor whose 20 endpoints hold 54 612 member rows each opens in under 1 ms, finds in about 20 ms, copies in about 200 ms; a values.bin of 10 MB (160 Fields of 16 000 floats, each token under a READ's 65 535 bytes) opens in about 7 ms, takes a snapshot in about 6 ms, finds in about 200 ms, copies in about 200 ms. A descriptor of 4 MiB in bytes was not built: its cost here is its rows, which the deep one exercises; its parse time is not measured. The 4 MiB ceiling itself is L-1 |
| V-1g | Done (the owner, 12 November 2026: a long array as Eclipse shows one - "they thought it through" - everywhere): in the Values and the JSON trees a container of more than 256 members opens as ranges of 256, `[0 … 255]`, `[256 … 511]`, …, and ranges of ranges past 65 536 (`[0 … 65535]` holds 256 ranges of 256); a range opens like any row and says how many it holds ("256 items"; a JSON object's range "256 keys" with its first and last key as its value). The "Show 256 more" row is gone. Any element is a few levels down and only the rows on the way are made: Find reaches a match at the very end of a 10 MB JSON array (about 290 ms) where it used to stop short, and a find in a 10 MB values.bin makes about 2 000 rows instead of 100 000 (about 100 ms, was 200). Copy treats a range as its elements: from the data when shown whole, and a JSON range as its members in brackets, as the file writes them. A JSON scan marks where every 256th member begins when a long container is first opened, so a range reads from its own place |
| V-1 follow-ups | From the architect's review of V-1b: counts in a category and group row while Find is on; one parsed descriptor shared by the Descriptor and Values codecs and handed out by the context. From the designer's sign-off of V-1d, to watch: with Find open in a table, the filter's × (clear) and the Find bar's × (close) sit close together; if people confuse them, a text Clear button or a × inside the field's edge. From the designer's V-1 layout, not yet in V-1c: a changed value fading from `infoContainer` (a static mark today), the count of values changed since Hold, the rate reached on the status line, a Bytes pane linked to the rows, `Decode with ▸` listing every descriptor at hand | From the reviews of V-1f, for later: a busy cursor for a Find or Copy longer than 400 ms; a changed member marked in an opened Field (today the Field is marked by its bytes, a folded member only by its summary); rows Find made released, or a value computed in `data()` from the shown snapshot instead of filled into every made row at each snapshot (100 000 rows: 18 ms); `wholeShown` passed down a copy rather than walked up per row; `kind` as an enum in the hot loops; a struct's members paged as arrays are; `QAbstractItemModelTester` over both models and the proxy through fetchMore, showMore and Find; a QML TreeView test of expand, showMore and Find then clear; a descriptor of about 100 000 endpoints and 4 MiB; Hold with rows opened, then released. From the reviews of V-1e, for later: the JSON Find walk scanning a member's bytes once (it scans them again at each level: bytes times depth, slow for a file nested hundreds deep) with an explicit stack; a time budget for Find beside its counts (a debug build runs several times slower); Qt's parse used for validation only below a size, or a validating scanner (its transient memory on a 16 MiB file is estimated at 100-250 MB, not measured); a scalar's find text computed in `data()` rather than kept per row; previews cut on a character, with "…"; a capability value copyable on its own; a JSON error that opens the Text tab at its line. From the reviews of V-1g, for later: a changed element marked on the folded range that holds it (today the Field is marked); one form for copying plain values, an array on one line and a range a line per element; the range span computed in one place for both trees, and a long JSON container counted and marked in one pass; a struct of tens of thousands of members as ranges too (the descriptor bounds it); an object range's first and last key in its spoken name; a last range of one element shown as that element; a folded range previewing its first values. A Values array has at most 65 536 elements (`Limits::maxArrayElements`), so its ranges never nest today; JSON's do.
| H-2a | Done: editing in Hex, off until **Edit**. The actions are pictograms on the window's toolbar, as in an editor: Edit (a pencil, a switch), Save, Undo, Redo, after the connection group. They act on the Viewer's tab in front only - as an editor's toolbar acts on the editor in front; no other panel keeps edits to save, it writes to the device at once - each tooltip names that file, and with no file they are disabled, never hidden (the owner, 12 November 2026: "put them by the ⋯, it takes space", then "pictograms, not text" and "a general toolbar as in Eclipse"). The menus carry the same: File › Save ("Save locally" for a device's file, Ctrl+S from anywhere in the window) and Edit › Undo, Redo, Edit the bytes, Discard the changes…; the file's own menu is its tab's - a right click, or the Menu key or Shift+F10 on the tab - with Discard and "Save the edited bytes as…" while there are edits; there is no `⋯` (the owner: "just a right click on the file"), so a file with one view has no row above its content and the row of views (Table, Text, Hex) shows only when there is a choice (`menuButtonShown`). The library's FileViewer keeps the pictograms and `⋯` on its own row for a host without a toolbar or tabs (`editToolsShown`). Ctrl+S saves inside the Viewer in any view and from the rest of the window, except the Device files list, where it stays Download; Ctrl+Z and Ctrl+Y act in the bytes only. Undo and Redo work with editing off, and the pictograms never take the keyboard from the file. The pictograms are painted (`ToolIcon`), so a host needs no SVG plugin. Two hex digits write a byte, the first the high one, and move on; a letter in the text column writes one; overwrite only, never a size change. A byte that differs from the copy on this computer shows three ways - the warning colour, underlined in both columns, a dot before its row's offset - the status line says "Editing · 1 byte changed", and the tab carries a dot. One Ctrl+Z takes back what was typed in one go; typing after a save starts a new step. Save writes through a temporary file and reads the text, table and codec again. Closing a tab (one, the others, all), Reload (the ⋯ menu, the tab menu, Ctrl+R), opening the file again from the device and quitting ask first - Save, Discard or Cancel, Save the default - in one question for every file with edits; a file opened or read again keeps its edits. The edits live in `FileContent`; the grid reads its bytes without detaching them and lets go of its copy before each edit, so typing never copies the file (tested on 4 MiB) |
| H-2b-1 | Done: **Paste over the bytes** (Ctrl+V while editing) - the clipboard read as hex in the hex column, exactly as Find reads hex, and as UTF-8 in the text column, as Find reads text; written from the selection's start or the cursor, never past a selection or the file's end, one step to undo; the status line says what happened ("Pasted 2 of 3 bytes: the rest would pass the file's end"); hex that does not read is refused in words, never guessed. **Replace** (Ctrl+H while editing): a row under Find, the replacement read as Find's kind and the same length (a file keeps its size, refused in words otherwise); Replace writes over the selected match and selects the next (a first press finds); Replace all goes left to right, never overlapping and never into bytes just written, up to 10 000 at once, as one step to undo (one announcement to the grid, however many places); its result on a line of its own under the row, whole and wrapped, coloured by the outcome the grid gives (done, partial, refused) rather than by its words; the replacement's length beside its field, in the error colour when it is not what Find finds; a one-byte match replaced as any other; the same bytes refused ("nothing would change"); Ctrl+H without Edit opens Find and says why. A paste that went in whole is news on the status line, cut short a warning, refused an error, the whole of a cut line on hover. Both in the grid's right-click menu and the client's Edit menu, offered while editing |
| H-2b-2 | Done: the device's layer. When a file is read for the Viewer, its bytes as read are kept in the device's own folder - `.device-bytes/<the copy's path in it>`, with a `.json` saying the device's path, the size, when they were read and a SHA-256 of them, checked whenever they are read back (`DeviceBytes`; `DeviceFileTransfers` keeps them, the host gives `OpenFiles` the lookup). Kept locally and moving with the device's folder, until there is a project to keep it in (the owner, 12 November 2026: not in the computer's application data); found again from the copy alone, offline, after a restart. Without them, or when they do not check, the layer is not known - nothing is shown and nothing says the copy is the same. Three layers in the grid: an edit not saved in the warning colour with a solid underline and a row dot; a byte saved here but not the device's in the info colour with a dotted underline; the status line names the device's byte at the cursor ("The device's: 54"), and the bottom line says "Saved here · 1 byte differs from the device", when they were read in its tooltip ("the device's bytes as read at …" - the device as read, not the device now). **Restore the device's version…** (the Viewer's ⋯ menu, the tab's menu, Edit) asks with the count of bytes that go back, edits not saved included, Cancel focused, and makes every byte the device's as one step to undo (the whole before and after held as shared arrays); it writes nothing - it is saved like any edit. A copy of another size than the device's is refused in words: read the file again. The host names the device's folder when it opens a file (`openIn(…, deviceFolder)`); a copy outside it keeps no record, and the transfer's row says why; a download that keeps none removes an older record of the same copy, which would no longer be true; a record of another device path that names the same copy is not this copy's. On Windows `.device-bytes` is hidden. The footer's tooltip tells "the same as the device's bytes as read today at 12:32" from "not known". F-4 reuses the record: a hash other than the record's is a conflict |
| L-1 | The owner, 12 November 2026, for later: raise the descriptor's ceiling so a descriptor of 10 MB and more fits. Nothing in the format stops it - its sizes and offsets are u32 - the 4 MiB is a policy constant (`Limits::maxDescriptorBytes` in the SDK's `WireTypes.hpp`, mirrored by `web/telemetry.js`), checked by the builder, the parser, the client's bootstrap (a larger one connects files only) and the web client. The byte limit alone is not enough: the counts bound a descriptor's size too (4096 types, 65536 endpoints, 256 members in a struct, 262144 value nodes), so they rise together, with the SDK's contract tests and the JS codec. The file protocol (Resource) is not the limit: its READ cursor is u64 and STAT gives a file's size as u32, so a file can be up to 4 GiB; one READ carries at most 65535 bytes (`u16 dataSize`), in practice what the transport's frame holds - 64 KiB in the client, 8 KiB in the emulated device. A 10 MB file is about 160 reads of 64 KiB or 1280 of 8 KiB, one round trip each: at 2-5 ms per round trip on Ethernet, seconds. The device's frame size is the lever for large files and belongs in this slice |
| H-2a follow-ups | Done (telemetry-ux #183): Go to the next changed byte (F8, Shift+F8 the previous), as Next and Previous difference below; Find (Ctrl+F) and Go to (Ctrl+G) in the Edit menu for the file in front - Find in every view, Go to in Hex and Text, off elsewhere. From the reviews of H-2a, for later: Find's count recounted once a run of typing ends rather than at every key; the codec view's place (an opened row, the scroll) kept across a save, which reads the file again; one undo step for a run of typing only while it goes on forwards (today an overwrite inside the step's span joins it too). From the designer, 12 November 2026: Details' "Edit" (it writes a Field to the device) renamed "Write…", away from the toolbar's pencil, which edits bytes on this computer |
| H-2b-1 follow-ups | From the reviews of H-2b-1, for later: a selection of one byte, which today reads as no selection (its ends are the same), so a paste over one selected byte runs on to the clipboard's length; a selection that can be one byte long, or the paste's tooltip saying so. Restore the device's version (H-2b-2) asks Save, Discard or Cancel first when there are edits not saved, as closing a tab does |
| H-2b-2 follow-ups | Done (telemetry-ux #183): **Next and Previous difference** (F8, Shift+F8, and in the Edit menu) over edits not saved and bytes other than the device's alike - in a large file the dotted byte is usually out of view. Each selects a whole run of such bytes: forwards from the cursor, a run that starts there included and one it is inside passed, so a press after a press goes on even past a run of one byte; backwards from the selection's start. No wrapping round: past the last, "No difference after the cursor." on the status line. From the menu it shows the file in Hex. From the reviews of H-2b-2, for later: the device's bytes read only when first needed, or mapped (`QFile::map`; on Windows the mapping released before `keep()` replaces or `forget()` removes the record, which otherwise fails), not held whole for every open copy; the record hashed from the pieces as they arrive and copied with `QFile::copy`, not read, hashed and written again on the GUI thread (about three passes of 64 MiB at worst), and not hashed again at every read; a record that could not be kept said once in the Viewer, not only in the transfer's row |
| H-1 follow-ups | From the designer's audit of H-1: try the grid's screen-reader role with NVDA (a painted item with `Accessible.Table` may be read as an empty table; a read-only `EditableText` is the fallback); the Viewer dock shows two rows of tabs (the dock group's, then the files') - give the Viewer its own place in the layout pass |
| F-4 | Write to the device; renaming the device. In four parts: |
| F-4a, F-4b | SDK: a file's interface is `size`, `read`, `write(cursor, bytes, final)` and `save(cursor)` - what a file can do is which of them it has. SAVE (operation 5) persists what a file holds, at once or in steps, and STAT says Savable; `files::FileWriter` writes a whole file in pieces, or saves one; the encoded backend admits WRITE and SAVE. The device is renamed through its identity file's `write()` and `save()`: `ConnectionSession::renamable`, `keepsName`, `rename()`, `renameFinished(RenameResult, problem)` |
| F-4c | UX: `DeviceFileTransfers::upload()` - a saved copy written back in the same queue as downloads: the device's file read and compared with the copy's record (changed since it was read, or never read here, writes nothing unless "Write anyway"), written whole, saved when the device keeps files, read back; the bytes read back become the record, marked as written. `OutcomeRole` and `StepRole` for the rows, `retry(row, overwrite)` |
| F-4d-1 | Done: **Write to the device…** - the fifth pictogram after Save (an arrow up out of a tray), File, and the tab's menu. Off, with the reason in its tooltip: not connected, Read-only, a file the device does not let be written, another size (the device cannot change a file's size), the same as the device's bytes. The question says how many bytes differ from the device's bytes as read and when, the whole file's size and the device's path; edits not saved are saved first; when the device's bytes are not known here it says so and its button is Write anyway. While it runs the tab shows ↑ and the transfer row its step and progress; Edit, Save, Undo and Redo are off. After it: "Written · checked", "· kept until the device restarts" for a file without `save()`, "1 byte reads back different" in the warning colour; the hex status "Same as the device's bytes as written today at …". A device changed since the copy was read: "The device's capture.bin changed after it was read" - Write anyway, Open the device's version (a tab of its own), Cancel. A write stopped part way: "capture.bin may be part old, part new" - Write again, Close; its record is forgotten. The emulated device's `/config/settings.csv` is writable and kept, `/data/capture.bin` writable until the emulator closes |
| F-4d-2 | Done: **Device › Rename the device…**, on when the device lets itself be renamed and changes are allowed (the designer: the Device menu is enough; the chip keeps no menu for one item). The field starts with the present name, selected; "ID … stays the same. Programs that connect later see the new name."; checked as it is typed - "It starts or ends with a space.", "Too long: 70 of at most 64 bytes.", "A name cannot be empty.", a control character - with "7 of 64 bytes" beside it (a space while a word is typed is not shown as a problem); "This device keeps a name only until it restarts." when it has no `save()`. The end is said in the dialog, the name read back: "Renamed to Bench R. Its folder here is now Bench R [ID]." - or "stays … while something in it is open; it is still found by its ID." (the folder's name from `DeviceFileTransfers::deviceFolderName()`, the rule in one place) - "Renamed to X until the device restarts.", "Renamed to X, but …", "Not renamed: …", "Rename not confirmed: … Connect again to see the device's name."; Rename gives way to Close. The saved connection keeps its own label. The emulated device's identity is renamable and kept while the emulator runs, and its window follows |
| F-4 follow-ups | From the reviews of F-4d: whether a files-only device may be written to or renamed (both need changes allowed, which needs a ready connection today) and one shared reason for Write and Rename; the enums QML matches by number registered for QML (pinned by `static_assert` until then); the grid's own menu gated while a write waits; a check of Write after a reconnect and of a rename cut by a disconnect; a "write incomplete" mark kept across reconnects; the status-bar line while writing (not needed while the panel comes forward); a kept previous version of the device's file, to write back |
| F-5 | Done (telemetry-sdk #56): the SDK document `doc/DeviceFileConventions.md` - every file under `/telemetry/`, who makes it, what a connection does when one is missing or wrong (TCP and serial), the order of a file table, what a host may write, the rules for a device's own file names, the limits. Writing it found and fixed: the session's write guard named the whole `/telemetry/` folder and would have refused an RPC mailbox, now the six protocol files by name (`ConnectionSession::protocolFile`); an identity never set read as broken, now as none; the code generator's default path without `.bin`. Here: Write to the device is off for those six files, its tooltip first - "/telemetry/identity.bin holds the device's name: use Device › Rename the device…", the others "is one of the connection's own files and is not written from here" (the designer's words and order); telemetry-ux no longer queues such a write and no longer calls the session's refusal a dropped connection |
| FL-1a | Done: the Files explorer's header buttons always shown, a disabled one saying why in brackets in its tooltip and to a screen reader ("Show the project folder (no project open)", "(not connected)", "(select a file first)", "(the device lets none of these be read)"); `IconToolButton.disabledReason` in telemetry-ux. See [the lifecycle of a device's files](#the-lifecycle-of-a-devices-files-fl-1-15-november-2026) |
| FL-1b | Done: a descriptor that cannot be read says why in the files-only card's words, never a status number ("This descriptor cannot be read: its fingerprint does not match its content, so it was changed after it was built. It is shown as Hex."); values.bin beside a broken descriptor is read with the connected device's descriptor of its fingerprint, and says why when there is none (telemetry-ux) |
| FL-1c | Done: the connection's own files are read-only in the Viewer when opened from the device, each with the designer's reason ("Read-only: the device's firmware makes descriptor.bin. To change its bytes, save a copy outside the device's folder."); Edit, Paste and Replace off with it; a copy a codec cannot read offers Restore the device's version and Read again from the device |
| FL-1d | Done: Open or Read again over a project's copy saved differently from the device's bytes as read, or whose device's bytes are not known, asks first - "Replace the project's copy of settings.csv?" with Open the device's version (primary), Replace the project's copy, Cancel (focused); `DeviceFileTransfers::copyState` in telemetry-ux. Since 1.7.0 it opens beside the copy and asks nothing |
| FL-1e | Done: the Viewer's footer says first how the copy stands with the device's file ("Same as the device's · read 12:04", "Saved in the project · 3 bytes differ from the device's", "Written 12:10 · read back the same", "! The device's file changed after 12:04", "The device's bytes are not known", "Read-only · made by the device's firmware", "· not connected"), the times on hover, a change announced; Save in the project, Read again from the device, Save a copy as…; a `≠` after a file whose copy differs in both trees; `.device-bytes` hidden; a copy opened from the Project tree is the device's file. See [the state line](#the-state-line-the-marks-and-one-document-fl-1e) |
| FL-1f | Done: on connect, a project's descriptor of another fingerprint is kept as a device version once and the Log says so; its viewer shows "This descriptor is not the connected device's (3f2a… against 9b10…)" with Read again; a downloaded descriptor is checked against the one read at connect. See [the firmware changed](#the-devices-firmware-changed-fl-1f) |
