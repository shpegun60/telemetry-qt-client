# The Watchlist as Live Expressions

14 November 2026. The owner wants the Watchlist "as close to Eclipse /
STM32CubeIDE Live Expressions as it gets": every Field but Commands and
Services watched, struct members and array elements included (S3-A); a list
of whole paths and a tree (WL-2); Original / Dec / Hex, no binary (WL-3); a
"+" row taking typed or pasted paths (WL-4); editing in the row (W-2). The
designer's spec follows (`qt-ui-design`, `frontend-design`); the slices are
in [ROADMAP.md](ROADMAP.md).

## Decisions taken with the spec

- Changing the Watchlist while it polls (the Details family's fix 8) is built
  (14 November 2026): boxes, add, remove, Undo and Clear work between two
  reads; a new row shows "Next read"; a recording carries on as a new session
  ("Recording continues as session 2 from 12:04:31: the Watchlist changed.").
- Ticking a large array adds every element at once, with Undo as the guard,
  no question first; the row limit still applies.
- Ctrl+C in the Watchlist copies `path = value` (Details' rule); values.bin's
  Ctrl+C copies the bare value, as it does now.
- S3-A as built (14 November 2026), from the designer's and the architect's
  checks: refusals name the Field ("device.Log is write only, so it can't be
  watched.", "data.Empty has no values to watch.", "… is larger than the
  Watchlist reads at once (64 KiB), so it can't be watched."); a range row is
  named by its range, `data.Samples[0 … 255]`, as the tree shows it; ticking a
  single row says what it added, with Undo ("Added device.Config.Gain"); "no
  room" counts what would be added ("Watching all of data.Samples adds 16,384
  values; the Watchlist has room for 1,024 more of its 1,024. Remove some
  first."); a struct's box says what a click does ("Click to watch all 3
  members."); a group's values are added in tree order.

## The designer's spec

Slices S3-A, WL-2, WL-3, WL-4, W-2 (ROADMAP.md). Base: family_spec.md (A, B). Code today: WatchlistPanel.qml. Sizes at the default 13.3 px body; they scale with zoom.
What Eclipse/CubeIDE does, from its own documents and community pages (CDT help "Adding expressions"; cdt-dev 2012 on the "Add new expression" node; ST community threads), not from memory: an "Add new expression" node at the tree's end, typed inline; Number Format for the whole view from the view menu, or for selected rows from their context menu (natural, decimal, hex, plus octal and binary, which we drop); arrays and structs expand under their expression; values written in place while the target runs (CubeIDE 1.5+). We keep all of that and add completion from the descriptor, errors in words, and a list view beside the tree. Eclipse's column order was not established from those sources; the family's order applies.

## A. Row anatomy
**A1. Columns** - the family's, in its order, two added at the right end:
`| 6 | [tree: depth×16 | chevron 16] | Name | 12 | Value | 12 | Type | 12 | rw 14 | 12 | Status | × 22 | 6 |` + today's `scrollReserve`. No box slot (the boxes are what fill the Watchlist). Header row as family A9: "Name", "Value" (right-aligned), "Type", "rw", "Status", caption `textSecondary`, 1 px `outlineVariant` rule; hidden while the Watchlist is empty.
- **Name** fills, min 96 px: the whole path in the list, the last segment in the tree.
- **Value**: family A3 (grows only; min 56, max min(220, 40 %)); numbers, hex and bools right-aligned and never elided; names and summaries left-aligned, eliding right.
- **Type**: family A7 words, 40..128 px.
- **rw**: family A8. List: every row shows its Field's mark (a member has no parent row to carry it). Tree: Field rows only, members blank.
- **Status**: appears once any row has a word, then grows only like Value (reset on Clear, zoom, descriptor change).
- **×**: 22 px, on hover and on the current row, as today.
The green OK dot goes: a fresh value in `textPrimary` is the OK state (family A6). A column of identical dots was noise and made a problem row no louder.

**A2. Hide order** (family A3, driven by the room left for names): below 140 px rw hides; below 120 Type narrows to 40; below 96 Type hides; then Status shrinks to a 14 px glyph (`warning` ToolIcon in `warning`; `info` in `textSecondary` for "Not on device"), its word moving to the tooltip and accessible name. Name, Value and × never hide. Today's two-line rows (`tableRows`) go; a row takes a second line only while edited (D). Check: at 320 px Name ~140 | Value | Type; at 480 px every column shows.

**A3. Fonts and colours** - family A4, plus:
| Part | Font | Colour |
|---|---|---|
| List path prefix (`device.Config.`, `data.Samples`) | body, application, Regular | `textMuted` |
| List leaf (`Gain`, `[3]`) | same | `textPrimary` |
| Tree group (`device`, `data`) | body, `headingWeight` | `textPrimary`; count at the right edge "3 watched", caption `textMuted`, "· 1 changed" `info` |
| Tree struct, array, element, member names | body, Regular | `textPrimary` |
| Failure words "Read error", "Timed out", "Refused", "Bad reply", "Unsupported", "Unavailable" | caption | `warning` (the word is the second cue) |
| "Not on device" | caption | `textSecondary` (a fact, not a failure) |
A selected row is all `selectedForeground`. Stripes, hover, selection and the 2 px `focusRing` frame: family A9. List elision: the leaf stays whole while it fits alone and the prefix elides in its middle (`dev…Config.Gain`); two Texts, prefix width = Name width − leaf width; the full path in the tooltip.

**A4. A member's path.**
- **List**: one row per leaf, whole path: `device.Config.Gain`, `data.Samples[3]`, `device.Calib.Phase[2].Offset` (prefix `device.Calib.Phase[2].`, leaf `Offset`). Order as added (Eclipse's); a click on the Name header toggles path A-Z and back, with the family's quiet sort mark.
- **Tree**: ancestors built from the path, only above something watched: `device` > `Config` > `Gain`; `data` > `Samples` > `[3]`; an element that is a struct is a node `[2]` with its members under it. Descriptor order. Unwatched siblings never show (this is not the Device tree). Paths the device lacks go in a last group, "Not on this device", each row showing its full typed path.

**A5. The struct row (tree).** Name `Config`, Regular; Type `struct (3)`, or the struct's type name when the descriptor carries one (descriptor v3.1: `emulator::Config`, its scope muted and given up as `…::Config` first when the column is narrow); rw its mark; Status the shared read's word (members leave Status blank: one read, one outcome). Folded Value: the watched leaves in the family summary grammar, first four then "…": `{Gain 1.5, Enabled true}`; a partly watched array the same, `{[3] 512, [7] 498}` (braces mean a selection; values.bin's `arrayPreview` only when every element is watched). Open: blank. Each value in its row's format. Tooltip "device.Config · struct (3) · 2 of 3 members watched, read together · read 12:04:31".

**A6. Change mark and stale.** Changed: family A6, the value in `info` + 2 px `info` line at the row's left edge for one reading, **held at least 1 s** so one change still shows at a 100 ms interval (a Watchlist addition values.bin may adopt); never on groups (their count says "· 1 changed"), the selected row or a row being edited; a folded struct carries its members' marks. Stale: last value italic `textMuted`, tooltip "1.5 · read 12:04:31, not since"; while polling a value is stale when its read failed or none came for 3 intervals or 3 s, whichever is longer, and after a disconnect; Stop is deliberate, not stale. Not read yet: "–" `textMuted`.

## B. The header
One `Type.controlHeight` row, today's order, two controls added before ⋯: `[Read once] [Start] Every [1 s ▾]  ···  [List|Tree] [Original|Dec|Hex] [⋯]`
- **Segments**: FileViewer's Values|Hex pattern (checkable Buttons, `flat: !checked`, one ButtonGroup, caption text); active `stateSelected` + `textPrimary`, others flat `textSecondary`; Left/Right move between segments. Tooltips "List: one row per path", "Tree: grouped by path, as in the Device tree", "Original: as the type means it (1.5, High, true)", "Dec: integers and codes in decimal (2, 1)", "Hex: the value's bits, floats included (0x3FC00000)".
- **Giving way**, each step measured from the controls' implicit widths as `everyShown` and `readOnceInBar` are today: (1) "Every" hides; (2) the format segments become one menu button showing the current form, "Hex ▾", as wide as "Original ▾", with three radio items; (3) Read once moves into ⋯; (4) List|Tree moves into ⋯ as two radio items. Measured at the default zoom: everything at ~500 px; 360 px keeps Start, interval, List|Tree, format button, ⋯; 320 px keeps Start, interval, format button, ⋯ (~255 of 308 px).
- **⋯ menu**: Read once and List view / Tree view while not in the bar | Expand all / Collapse all (tree) | Copy all (`path = value` lines as shown) | Find (Ctrl+F) | today's two read modes | "Clear the Watchlist…" (its dialog counts values: "Remove all 12 values from the Watchlist?"). "Watch the selected Field" only for hosts without tree boxes.
- **Find** (Ctrl+F): the family's field in a row under the header, "Find by name or path (Ctrl+F)", "3 of 12" at its right; the tree keeps matching rows' ancestors; Esc clears and closes.
- **Saved with the project's Watchlist**: the view, the Watchlist's format, each row's own format and the tree's folds. They are the view's only; polling, writes, recording and Trend are unchanged.

**Formats (WL-3).** Hex: `0x`, uppercase, zero-padded to the type's width, the number's bits most significant first (not the byte order in memory). No form groups digits. A copy takes what is shown.
| Type, value | Original | Dec | Hex |
|---|---|---|---|
| u16 230 / i16 −1 | 230 / -1 | 230 / -1 | 0x00E6 / 0xFFFF |
| f32 1.5 / f64 1.5 | 1.5 | 1.5 | 0x3FC00000 / 0x3FF8000000000000 |
| bool true / enum High (2) | true / High | 1 / 2 | 0x01 / 0x02 |

## C. The "+" row (WL-4)
- **Place**: right after the last row, outside the scrolling list (ColumnLayout: list height = min(content, room), then the + row), so it follows a short list and stays at the bottom edge of a long one; both views. Present whenever the device has telemetry, also before connecting (paths are words).
- **At rest**: 22 px, no stripe; a 16 px slot with "+" (body `textSecondary`), then "Add a path" in `textMuted`; the whole row is the target, hover `stateHover`.
- **Editing**: a click, Insert from anywhere in the Watchlist, or Down from the last row turns the text into the family editor (22 px, 1 px `outline`, `fixedFamily`, from the text x to the × slot); "+" stays. Placeholder "device.Config.Gain, data.Samples[3]".
- **Completion popup**: a Popup with a ListView, under the field (above it when there is no room), the field's width (min 240 px), up to 8 rows then scrolling. Family rows: the candidate path (typed part `textPrimary`, the rest `textSecondary`), its Type at the right, "watched" in caption `textMuted` for a leaf already in the Watchlist; groups DemiBold with "4 values". Candidates: first the next segment (`device.` lists device's Fields, `device.Config.` its members, `data.Samples[` one row "data.Samples[0..63]  u16"), then paths whose last segment contains the typed word ("gain" finds `device.Config.Gain`); descriptor order within each. Commands, Services and write-only Fields are never listed. Nothing is highlighted until Down, so a bare Enter adds exactly what was typed.
- **Keys**: Up/Down highlight; Enter on a highlight, or a click, fills the field with it (a container gets "." or "[" and the popup moves to its children); Tab completes the common prefix while the popup is open, else moves focus; Enter with no highlight adds; double-click on a leaf adds; Esc closes the popup, a second Esc leaves the row with its text kept.
- **After adding**: the row (a struct's or array's leaves, in descriptor order) is appended, its ancestors opened in the tree, scrolled into view; the field empties and keeps focus. The message line under the + row (caption `textSecondary`, the Device tree's "Added 4 · Undo" pattern): "Added device.Config.Gain · Undo", "Added 3 values of device.Config · Undo".
- **Paste of several lines** (any line break) adds them at once, not into the field: lines trimmed, empty ones skipped; a line copied from the Watchlist, Details or values.bin (`path = value`, `path<Tab>value`) gives its path. "Added 5 · 1 already watched · 1 not on this device · Undo". One pasted line fills the field and waits for Enter.
- **Errors in words**, the same line while typing, `textSecondary`; `error` only where Enter refuses:
  - "device.Config has no member Gainn. Did you mean Gain?" / "data.Samples has 64 elements, [0] to [63]." Enter still adds a missing row (the owner's rule).
  - `error`, Enter refuses and the text stays: "control.SetEnabled is a Command. Only Fields can be watched." / "device.Key is write only, so it can't be watched." / "Write a path such as device.Config.Gain or data.Samples[3]."
  - "device.Config.Gain is already watched." Enter selects that row and empties the field.
  - Not connected: the popup's one line "Connect to complete paths from the device."; Enter adds, checked when a descriptor arrives.
- **A path the device lacks**: an ordinary row; Name as typed, Value "–", Type and rw blank, Status "Not on device"; tooltip "device.Config.Gainn is not in this device's descriptor. The row stays and is read on a device that has it." Never read, written or recorded; F2 or the menu's Edit path fixes it; on a device that has it, the row fills in place.

## D. Editing in a row (W-2, S3-A)
- **W-2 as built**: double-click the value, F2 or Enter on the current row; Enter writes then reads back; Esc or a click elsewhere cancels; works while polling (the row keeps its place, its change mark pauses).
- **Opens only** when the row is writable, its Field exists and changes are allowed. Changes off: no editor; the message line "Changes are off. Allow changes to write device.Config.Gain." with LinkButton "Allow changes" (the toolbar's lock action). Read only: F2 says "device.Voltage is read only." (never silent).
- **Editor**: the family's in-cell editor at the value's alignment (digits stay put), filled with the value in the row's format, selected. Bool/enum combos as wide as their widest item + 24 px; items by name, each code in `textMuted` at the item's right in the row's format (`2`, `0x02`); "Enter code…" stays.
- **Member and element rows take two lines while edited.** Line 2, caption `textSecondary`, 12 px `info` ToolIcon: "Now 1.48 · Writes all of Config, its other 2 members as last read." (element: "…Writes all of Samples, its other 63 elements as last read."); "Now" follows each reading while polling, in `fixedFamily`. Tooltip: "The device writes Config whole. Config is read, Gain is changed in it, and the whole struct is written and read back. A change the device makes to another member in between is overwritten." The button reads "Write all" on a member, "Write" on a whole Field. Enter is the confirmation; no dialog per write (tuning a gain is many writes, and the sentence is in view at the moment of Enter).
- **A write accepts any form**, whatever the row's format; the form is in what is typed:
  - `0x…` (any case, `_` ignored): integers and enum codes as that number; f32/f64 as raw bits (`0x3FC00000` writes 1.5); signed types as bits at their width (`0xFFFF` in i16 writes −1); more digits than the type has: refused.
  - Decimal (`2`, `-3`, `1.5`, `1e-3`): the value; an f32 keeps the family's "Encoded: 2.0000000298 (f32)" when it differs. `true`/`false`/`1`/`0` for bool; an enum's name or code.
  - When the typed form differs from the row's format, line 2 (or a caption at the editor's left on a whole-Field row) shows what will be written, in the row's format: `0x40000000` in an Original f32 row shows "= 2"; `2` in a Hex row shows "= 0x40000000".
  - Parse errors under the editor in `error`, naming the range in the row's format: "Enter a number from 0 to 65535 (0x0000 to 0xFFFF)."
- **Outcome**: "Wrote device.Config.Gain = 2 · read back 2." A different read-back: 12 px `warning` glyph + `textPrimary` "Wrote device.Config.Gain = 3; the device reads back 2.5." A struct larger than one write: no editor, "device.Table is larger than one write, so one member can't be written."

## E. Tree boxes for members (Device tree, S3-A)
- **Family B stands, its exception lifted**: every scalar leaf at any depth (members, elements, members of elements) has an enabled box; a struct's, an array's and an element-struct's box is tri-state over its leaves, exactly a group's; group and category boxes count leaves.
- **Clicking**: empty or partial adds every leaf not yet watched; checked removes them all; the tree's status line "Added 64 · Undo" / "Removed 3 · Undo". Undo is the guard, so nothing asks first. If the Watchlist has a limit, the box says so and adds nothing: "Samples holds 4,096 values; the Watchlist takes 1,024 more."
- **Disabled, with reasons**: a write-only Field and its leaves, "A write-only Field can't be read, so it can't be watched."; a group with nothing watchable. The pre-S3-A struct reasons go. Boxes stay enabled while polling: fix 8 is a prerequisite of S3-A and WL-4 (without it, "Stop polling to change the Watchlist." stays).
- **Partial box**: tooltip "2 of 3 members watched. Click to watch all 3."; accessible CheckBox with `checkStateMixed`, name "Watch Config", description "2 of 3 members watched".
- **Copy path**: Ctrl+C and Alt+Shift+C copy any row's path except a category's (Fields, members `device.Config.Gain`, elements `data.Samples[3]`, Commands, Services); menu "Copy path  Ctrl+C"; status line "Copied device.Config.Gain". Values are copied where they are shown: the Watchlist, Details, values.bin.

## F. Keyboard and accessible names
**Keys** (Watchlist, both views): Tab: header controls → rows → + row. Up/Down, Home/End, PgUp/PgDn move; Down past the last row enters the + row, Up leaves it. Shift+Up/Down, Ctrl+click, Ctrl+A select several (Delete, Ctrl+C and Number format act on all). Left/Right fold, unfold, step to parent or first child (the Device tree's keys). F2/Enter write the current row (D); on a "Not on device" row they edit its path. Insert: to the + row. Delete removes, "Removed 3 · Undo"; Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z are the window's one Undo and Redo (UR-1), from the Watchlist as from anywhere but a text field. Ctrl+C copies `path = value` lines as shown; Alt+Shift+C paths only, one per line. Ctrl+F find. Shift+F10 / Menu: the row menu. Esc always steps out (popup → field → list): no keyboard trap. 2 px `focusRing` everywhere.
**Row menu**: Write… F2 (writable) | Copy Ctrl+C | Copy value | Copy path Alt+Shift+C | Number format ▸ (radio: "Like the Watchlist (Original)", Original, Dec, Hex) | Edit path | Show in Device tree | Show in Trend (numeric) | Remove Delete. A row with its own format ends its value tooltip "· shown in Hex (the Watchlist shows Original)".
**Accessible names**:
- List row: "device.Config.Gain, 1.5, f32, read and write"; description "Member of Config; writing writes all of Config. Read 12:04:31" plus whichever applies: "changed", "stale, read 12:04:31, not since", "read error", "not on this device", "shown in hex".
- Tree: "device, group, 3 watched, expanded"; "Config, struct with 3 members, 2 watched, collapsed, Gain 1.5, Enabled true"; "Gain, member of Config, 1.5, f32".
- Segments, checkable in their groups: "List view", "Tree view"; "Original format", "Dec format", "Hex format", tooltips as descriptions; the collapsed button "Number format: Hex".
- + row: EditableText "Add a path to the Watchlist", description "Type or paste paths, one per line. Down opens suggestions; Enter adds."; popup rows "device.Config.Gain, f32, watched". Editor: today's "New value for …", with line 2's sentence in its description.

## G. Empty states
Empty Watchlist: no column header; the + row first, then under it in body `textMuted`, at its text x:
- Connected: "Tick Fields in the Device tree to watch them, or type a path."
- Not connected: "Connect to a device to watch its Fields. Paths typed now are checked when it connects."
- Files-only device: only "No telemetry on this device."; no + row; Start disabled.
- Find, no match: "Nothing matches "volt"." + LinkButton "Clear the search" (family A11).
- Every row missing here: message line "None of these 3 paths are on this device."
- Start with nothing watched: disabled, tooltip "Add a value first."

## H. Walk-through
1. **Watch device.Config.Gain.** Today Config's box is disabled: a dead end unless the user opens values.bin and presses Start. New: Device tree, open device > Config (empty tri-state box), tick Gain (or Space); "Added device.Config.Gain · Undo"; the list shows `device.Config.Gain  –  f32  rw`; Start: 1.5. From the Watchlist instead: Insert, "gain", Down, Enter, Enter.
2. **Switch to hex.** One click on "Hex", no read: Gain `0x3FC00000`, Counter `0x00000014`, an enum `0x02`; the folded Config `{Gain 0x3FC00000, Enabled 0x01}`. One row: right-click > Number format > Hex. At 320 px: "Original ▾" > Hex.
3. **Add data.Samples[3] by typing.** Insert; "data.Sa" → popup "data.Samples  u16[64]"; Tab → "data.Samples[", popup "data.Samples[0..63]  u16"; "3]"; Enter. The row is appended, the field empties and keeps focus, "Added data.Samples[3] · Undo": 11 keys after Insert. A wrong index, "[64]", is caught while typing: "data.Samples has 64 elements, [0] to [63]."
4. **Edit Gain while polling at 100 ms.** F2 on Gain: "1.5" selected, line 2 "Now 1.5 · Writes all of Config, its other 2 members as last read."; type 2, Enter. Polling never stops; the next reading shows 2 with the change mark; "Wrote device.Config.Gain = 2 · read back 2." In Hex the editor holds `0x3FC00000`; typing "2" shows "= 0x40000000" and writes 2.0, as `0x40000000` does.
Friction left: ticking a 64-element array adds 64 rows at once (Undo is the guard); a mistyped path stays as a row that says so (F2 fixes it).

**Provider roles added**: `path`, `leafStart` (where the leaf begins), `typeText`, `access`, `writeScope` (the struct or array a write covers, "Config", and its other-member count), `missing`, `format` (the row's own, or ""), `formattedText(format)` (value, summary and editor text).
