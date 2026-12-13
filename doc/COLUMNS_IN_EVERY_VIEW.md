# CO-1: columns the user can resize, move, show and hide

Designer's spec, 12 December 2026. ROADMAP CO-1. The owner, the same day, on a
screenshot of the Watchlist whose Value, Type and rw columns sit together right
of a wide Name: "maybe make it everywhere so the columns can be moved?" - and,
later that day, "do everything but the dashboard for now". CO-1a (the model,
the header, the Watchlist) is built in telemetry-ux; CO-1b and CO-1c follow
(§9). Where building changed this spec, the text says so ("built:").

Read from:
- telemetry-ux at f14125a (SUB-1 push fit) with dt1/grid (DT-1, the value grid).
- telemetry-qt-client at 4d5e7b5.
- Screenshots rendered by the client's `tests/run_all.py` and telemetry-ux's
  `tests/qml_layout` suite (offscreen, Qt 6.12).

Skills applied:
- `qt-ui-design`: §0 context, §1 principles (affordance, Jakob's law, progressive
  disclosure, recognition over recall, error prevention, undo), §1.1 motion, §1.3
  keyboard, §2 WCAG, §5 severities for the audit.
- `frontend-design`: restraint (one new mark, the insertion caret), the words.

## 0. Context [qt-ui-design §0]

- **Platform.** Windows and Linux desktop, from about 820 x 620 up; the dark
  engineering IDE look, `Theme` and `Type` only.
- **Text.** Body 13.3 px at 100 %, zoom 80-200 %.
- **Users.** Firmware and test engineers at about 60 cm, mouse and keyboard.
  Keyboard-complete operation is required. English through `qsTr`, left to right.
- **Widths that matter.** 280 px (a narrow side dock), 420 px (a normal side
  dock), 1,200 px (the Watchlist or the Plot across the bottom).
- **What the columns are for.** Reading a value against its name, unit and state;
  the user moves a column to bring what they compare side by side, and widens one
  that cuts what they need.

## 1. What there is today [audit]

Every panel lays out its own columns from what it shows, with three rules shared
by all: numbers never elide, Name gives way first, and a column that has no room
goes or shortens (Type to its short form, Status to its glyph). Nobody can change
a column.

| Panel | Header row | Columns, in order | Notes |
| --- | --- | --- | --- |
| Watchlist, List and Tree | yes | Name, Value, [Min, Max, Mean, Age], Type, rw, Status, remove | the extras are shown by the user already (⋯ › Columns); rw goes below 7.2 em of room |
| Device tree | yes | Name (the tree), Type, rw, Value (with Values: on) | |
| Details and the Batch pane's values | yes, per section | Name (the tree), Value, Type | one table per section (request, response) |
| Batch list | yes | #, Operation, Item, Outcome | |
| Viewer: values, descriptor, JSON, Modbus map, CSV | yes | per codec | `TablePane` sorts by a header click |
| Files | yes | Name, Kind, Size | |
| Plot › Measure | yes | swatch, Name, Unit, Min, Max, Mean, ... | |
| Problems, Log, Transfers | no | one line each: glyph, source, words, time | the source goes below 360 px |

Findings:
- **C1 (Warning).** The owner's case: on a wide Watchlist the numbers sit at the
  right edge and the Name column takes the middle; there is no way to bring Value
  next to Name, or to give Type less room. [§1 performance load]
- **C2 (Warning).** A long path is cut in Name with no way to widen Name except
  widening the dock. [§1 affordance]
- **C3 (Opportunity).** The Watchlist's extra columns have their own menu; no
  other panel lets a column be hidden. [§1 consistency, Jakob's law]

## 2. The decisions

**D1. The automatic layout stays the default, column by column.** A column the
user has not resized keeps today's rules. Resizing one column fixes that column
only; moving one fixes nothing but the order. So a panel nobody touched looks
exactly as today. [§1 progressive disclosure]

**D2. One model, one header.** A column layout is data: the panel's columns and
the user's changes to them (order, widths, hidden ones). One UX component draws
every header row and takes every gesture; each panel keeps its own width rules
and reads the user's changes from the model. [§1 modularity]

**D3. Where the gestures apply.** Every panel with a header row (§1's table
down to Plot › Measure). Problems, the Log and Transfers stay lines: they have no
columns to compare, and a header row would cost them a line at 280 px. If the
owner wants columns there, they get a header row first; recorded as **Q1**.

**D4. Anchors.** A tree's first column (Name with its chevrons and guides) stays
first: indent guides belong to it. A row's trailing action (the Watchlist's
remove) and a leading swatch or number (Plot › Measure's swatch, the Batch list's
#) stay where they are and cannot be resized. Everything else moves.

**D5. Kept in the workspace, not in the project.** Columns are a person's habit,
not the project's data: a colleague opening the project keeps their own. One
layout per panel kind - the Watchlist's List and Tree each have their own, the
Viewer one per codec. Recorded as **Q2** because the ROADMAP asked; the default
stands unless the owner says otherwise. Built: kept beside the zoom, in the
project's `.telemetry/ui.ini` (this computer's state, never the `.tproj`
document) or, without a project, in the client's own settings.

## 3. The gestures [qt-ui-design §1 affordance, Jakob's law]

They are the gestures of every desktop table, so nothing needs teaching.

| Gesture | What happens |
| --- | --- |
| Point at the gap between two titles | the cursor becomes the horizontal resize cursor; a 1 px divider shows the full height of the header (`Theme.outline`) |
| Drag that gap | the column on its left takes the width; a 1 px guide (`Theme.accent`) runs down through the rows while dragging, so the edge shows against the content |
| Double-click that gap | the column on its left goes back to automatic: it fits what it shows, as before |
| Drag a title more than 6 px sideways | the title lifts (raised surface, 1 px border) and follows the pointer along the header; a 2 px `Theme.accent` caret marks the gap it will drop into |
| Release | the column moves there; Esc while dragging, or releasing outside the header, puts it back |
| Click a title | sorts, where the panel sorts (Viewer); otherwise nothing - a click never moves |
| Right-click the header | the header menu (§5) |

- The hit zone of a gap is 6 px, centred, so a divider is easy to take at any
  zoom; an anchored column's outer edge has none.
- Motion: the lifted title follows the pointer with no easing; the columns take
  their new place at once on release - a table that slides is harder to read.
  [§1.1]
- The caret is the one new mark this adds. [frontend-design restraint]

## 4. Widths [qt-ui-design §2, the shared rules]

- **Units.** A width the user sets is kept in body ems (`Type.bodyPixels`),
  rounded to a quarter: zoom keeps the proportion, and a layout made at 125 %
  looks the same at 100 %.
- **Least widths.** Name and other text columns: `Type.nameFloor` (a few
  characters and the ellipsis; the whole text is in the tooltip, as today).
  A number column: its widest number now shown - the divider stops there, since
  numbers never elide. If a wider number arrives later the column grows past the
  user's width; the user's width is the column's least, never its most. A glyph
  column (Status as a glyph, rw) cannot be resized.
- **A panel narrower than its columns.** Automatic columns give way first, by
  today's rules (Name to its floor, Type to its short form, Status to its glyph,
  rw goes). Columns the user sized keep their width. Built: no sideways
  scrolling; instead a column the user sized never takes more than 60 % of the
  panel, so a dock made narrower keeps room for its names, and a width given to
  Name is its cap - Name still gives way first. Nothing is squeezed under its
  least width.
- **Hidden.** A column the user hid is gone at every width; one the user showed
  from the menu stays at every width (the table scrolls when it must). A column
  nobody chose keeps today's automatic coming and going.

## 5. The header menu [qt-ui-design §1 recognition over recall]

Right-click anywhere on the header, or Shift+F10 / the Menu key on a focused
title:

```text
  ✓ Value
  ✓ Type
    rw
  ✓ Status
  ───────────────
    Fit "Type"
    Move "Type" Left          Ctrl+Shift+Left
    Move "Type" Right         Ctrl+Shift+Right
  ───────────────
    Reset Columns
```

- The checkable items are the columns that may be hidden, in their default order;
  an anchored column is not listed. The Watchlist's ⋯ › Columns (Min, Max,
  Mean, Age) becomes these items; that entry stays as a way into the same
  model.
- Fit, Move Left and Move Right name the column under the pointer or the focused
  one, so the keyboard reaches every gesture through the menu.
- **Reset Columns** puts order, widths and visibility back to automatic, in one
  step of the window's Undo (UR-1): Edit › Undo: Reset Columns (Ctrl+Z). No
  confirmation: it is undoable. [§1 error prevention]

## 6. The keyboard [qt-ui-design §1.3]

- The header row is one Tab stop, between the panel's own controls and its rows.
  Its first title takes focus; a 2 px `Theme.focusRing` outlines the focused title.
- Left / Right: the previous or next title.
- Ctrl+Shift+Left / Right: move the focused column (skipping anchors).
- Alt+Left / Right: narrower or wider by one em; Alt+Shift by four.
- Shift+F10 or Menu: the header menu, with Fit and Reset.
- Enter: sort, where the panel sorts.
- Esc: back to the rows, to the row that was current.

## 7. What it says [qt-ui-design §2, frontend-design words]

- Each title: `Accessible.role: Accessible.ColumnHeader`, name = the title,
  description "Column 3 of 6, 9 characters wide. Ctrl+Shift+Left or Right moves
  it; Alt+Left or Right resizes it; Shift+F10 for more."
- After a move or a resize from the keyboard: `Accessible.announce("Type moved to
  column 2")`, "Type 11 characters wide", "Columns reset".
- The divider's tooltip after the usual delay: "Drag to resize. Double-click to
  fit." (Built so; the once-a-session variant was not worth a stored flag.)
- Colour is never the only cue: the caret is also a gap the titles open around
  (4 px), and the focused title has its ring.

## 8. The model [D2]

In telemetry-ux, beside the panels (built under these names in CO-1a):

- **`ColumnArrangement`** (C++, `QML_ELEMENT`; `ColumnLayout` would clash with
  Qt Quick Layouts' type of that name): one per panel, found by its `key`.
  - The panel declares its `columns`: `id`, `title`, `kind` (`name`, `text`,
    `number`, `glyph`, `action`), `anchor` (`start`, `end` or none), `optional`,
    `shown` (by default).
  - The user's state: `order` (ids), widths (id to ems in quarter steps; absent
    means automatic), the ids the user showed and the ids the user hid.
  - `move(id, index)`, `moveBy(id, step)`, `setWidthEms(id, ems)`, `fit(id)`,
    `setShown(id, bool)`, `reset()`; `widthEms(id)` (-1 for automatic),
    `shownWhen(id, automatic)`, `optionalColumns()`, `canMove(id)`.
  - `state()` and `restore(map)` as a QVariantMap with a `version`; an id the
    panel no longer has is dropped, a new one takes its default place.
  - `reset()` is the one step it records in the central Undo (kind `columns`,
    "Reset Columns"); moves and widths are taken back by moving them again.
- **`ColumnHeader.qml`**: the gestures of §3, the menu of §5 and the keys of §6,
  laid over the titles the panel draws itself (they carry a panel's own
  sorting and tooltips), from the x and width the panel resolved for each
  column; `fromRight` for a panel whose columns hang from its right edge.
- **`ColumnStore`** (a QML singleton): the layouts by key (`watchlist.list`,
  `watchlist.tree`, `deviceTree`, `details`, `batch.item`, later `batch.list`,
  `viewer.<codec>`, `files`, `plot.measure`) and the history Reset records
  into. The client keeps the layouts in its workspace settings beside the zoom
  (the project's `.telemetry/ui.ini`, or the program's settings with no project
  open) and gives it the window's Undo; UX stays storage-agnostic.

Each panel's width code changes in one way: before its automatic rule for a
column it asks `widthEms(id)`, and it lays the columns out in `order`.

## 9. Slices

1. **CO-1a**: `ColumnLayout`, `ColumnHeader`, `ColumnStore`; the Watchlist (List
   and Tree), its ⋯ › Columns folded in; the client's workspace store.
2. **CO-1b**: the Device tree; Details and the Batch pane's values (one layout
   for every section of a panel).
3. **CO-1c**: the Viewer's tables (`TablePane` and the value, descriptor, JSON and
   Modbus views), Files, the Batch list, Plot › Measure.

Each slice is checked in its own suite with Qt's test APIs only (no input to the
desktop): a divider dragged and double-clicked, a title dragged and dropped and
an Esc that cancels, the keyboard path, the menu's items and Reset with its undo,
the least widths (a number column refuses to go under its widest number), a
layout kept across a restart and across zoom, screenshots at 280, 420 and 1,200
px, and the accessible names.

## 10. For the owner

- **Q1.** Problems, the Log and Transfers stay lines without a header row (D3).
  If you want their columns movable, they get a header row first.
- **Q2.** Columns are kept per person in the workspace, not in the project (D5).
  A project could carry a starting layout later if a team asks for one.

Both defaults stand and the slices go ahead; an answer only changes D3 or D5.
