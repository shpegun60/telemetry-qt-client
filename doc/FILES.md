# The Files dock and its viewers

The owner asked for this on 11 November 2026. It is an optional dock that lists the
device's files, downloads them and opens each one in a viewer chosen by what the
file is. The slices are F-1 to F-3 in the [roadmap](ROADMAP.md). This document holds
the design. The SDK plan for F-1 is added below once the architect has settled it.

## What the device gives today

The device serves a flat Resource filesystem:
- **List** returns the file names. The names carry paths, for example
  `/telemetry/descriptor.bin`.
- **Stat** returns a size and the Readable and Writable flags. It gives no kind and
  no time.
- **Read** returns a file in pieces. Its cursor can expire (`CursorExpired`).
- **Write** stores a file.

Today a device lists only the files it registers: `descriptor.bin`, `session.bin`
and `read-many.bin`. Logs and configurations appear once the firmware registers
them. A file's kind and its time need F-1 or later SDK work.

## Layout

There are two docks.

**Files** (`telemetry.files`):
- It is hidden by default and opened from View › Files.
- It opens tabbed with the Device tree, because both are catalogues of the device.
- It is 260 to 360 px wide.

**Viewer** (`telemetry.viewer`):
- It holds the opened files as document tabs, like an IDE's editor area.
- It is created on the first Open and tabbed with the Watchlist in the centre,
  where tables have room.
- Its position is kept in the saved layout. Its documents are not restored,
  because they would have to be read again.

```
 Files                                         [⇱][×]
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
  2 marked · 4.3 KiB          [Open]  [Download 2 files…]
 ── Transfers ─────────────────────────────────────────
  events.log  ███████░░░░  96 / 128 KiB · 42 KiB/s  Cancel
  2 more waiting                               Cancel all
```

### The tree

- **Folders** are virtual, built from the path segments. A folder row shows
  `n files · total size` in muted text and has a three-state mark.
- **Marks** choose the files to download. This is the same pattern as the Device
  tree's watch marks.
- **The current row** (the keyboard cursor) is what Open acts on.
- **Size** is right-aligned in tabular digits, from
  `QLocale::formattedDataSize(size, 1, DataSizeIecFormat)`. The exact byte count is
  in the tooltip.
- **Access** is written as words (`read`, `read, write`, `write only`). Below 360 px
  the column is hidden, and a file that cannot be read gets ` (write only)` after its
  name. Colour never carries access on its own.
- **Kind** is an optional column from 480 px: `Descriptor`, `Table`, `Text` or
  `Binary`. It names what Open will show.

### Downloading

- **What is downloaded:** Download acts on the marked files. With none marked, it
  acts on the current file and says so: `Download events.log…`.
- **Where it goes:**
  - One file opens a save dialog with its name already filled in.
  - Several files open a folder picker, and the virtual folders become real
    subfolders there.
  - The last folder used is remembered.
- **Files that cannot be read** are skipped, and the skip is stated in words.
- **Partial files:** a download writes `name.part` and renames it only when it is
  complete. A cancelled download never leaves a truncated file under the real name.
- **Order:** transfers run one at a time on the shared session, and the rest wait.
  The Watchlist keeps polling between the pieces of a transfer.

### The viewer

```
 ┌ descriptor.bin × ┬ events.log × ┬ gains.cfg × ┐
 │ [Summary][Endpoints][Bytes]      Compare with… ▾   Reload   Save as… │
 │ ……… content for this kind ………                                        │
 │ /telemetry/descriptor.bin · 4.2 KiB · read 12:04:41                   │
 └──────────────────────────────────────────────────────────────────────┘
```

The viewer is chosen by the file's kind:

- **Table** is for values, settings and logs.
  - Columns can be sorted and filtered, and they come from the kind's schema.
  - Numbers are right-aligned in tabular digits.
  - A log level is shown as a word plus a glyph, never by colour alone.
- **Text** is read-only at first. Editing and writing back come later, behind
  `Changes allowed` and a confirmation that names the path and the size.
- **Hex** shows offset, 16 bytes and ASCII in the fixed font.
  - `Ctrl+G` goes to an offset.
  - A selected range is read as u8, u16, u32 and f32, little-endian.
- **Unknown files** are sniffed. Valid UTF-8 with few control characters opens as
  Text, anything else as Hex. A `Text | Hex` switch is always there.
- **Files on disk:** File › Open file… (Ctrl+O) opens a downloaded file in the same
  viewers, with no connection needed.

### Rejected layouts

- **The viewer inside the Files dock:** at 260 to 360 px it is too narrow for a
  table or a hex view.
- **One dock per file:** each would need its own unique name and its own restore
  logic. The one case that needs two files side by side, comparing descriptors, is
  a mode of the descriptor viewer instead.

## States

| State | Files dock | Viewer |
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

**In the Files tree:**

| Key | Action |
|---|---|
| Up, Down | Move |
| Left, Right | Fold or unfold a folder |
| Space | Mark or unmark the current row |
| Ctrl+A / Ctrl+Shift+A | Mark every file / clear the marks |
| Enter | Open the file, or toggle the folder |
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
- File: `descriptor.bin, 4.2 kibibytes, read only, marked`.
- Folder: `logs, folder, 1 file`.
- Transfer: `events.log, 75 percent`.

**The end of a transfer** is announced with `Accessible.announce` on Qt 6.8 and
later. On 6.4 the status bar carries it, and focus is never moved.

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
- **`FileListModel`** (C++): the virtual folders and their totals, with the roles
  `name`, `path`, `isFolder`, `size`, `sizeText`, `readable`, `writable`, `kind`,
  `statStatus` and `marked`, plus a proxy for sorting and filtering.
- **`FilesPanel.qml`:** the toolbar, the tree, the action row and the transfers.
- **`TransferQueue`** (C++): one read in flight, read in pieces, `.part` then
  rename, cancel, and the rate.
- **`ViewerRegistry`** (C++ and QML): maps a kind to a viewer component and its
  decoder. A host can register its own viewers. The kind is resolved in this order:
  1. what the device registered;
  2. the known system paths;
  3. a sniff of the content.
- **The viewers:** `TableViewer`, `TextViewer`, `HexViewer` (with a lazy model for
  large files) and `DescriptorViewer`, plus `ViewerTabs.qml`.

### telemetry-qt-client

- The two docks with their default places and the saved layout.
- View › Files and File › Open file….
- The save and folder dialogs, and the remembered download folder.
- The status-bar transfer entry and the window-level shortcuts.
- Connecting the panel's provider to the session, as for the other panels.

### What the SDK must add (F-1)

- List, Stat and Read after discovery, in the same queue as Encoded requests.
- Decoding a Descriptor from bytes without a session, for files from disk and for
  comparison.
- A way for a device to say what a registered file is. Until that exists, only the
  system paths and the content sniff choose a viewer.

The architect's plan for these follows here.
