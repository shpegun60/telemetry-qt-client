# The window's layout against the IDEs

## Current Measure arrangement, 13 November 2026

The implemented default refines the study below without adding a dock for every
document. Device tree and Files share the left stack; Trend and Viewer share the
centre; Details is on the right. Watchlist and the diagnostic panels share one
bottom stack. Existing saved layouts remain authoritative until an explicit reset.

```text
+--Device tree | Files--+--Trend | Viewer-----+--Details-------+
| endpoint navigation  | plot or open file   | selected input |
| Project/Device files |                    | and result     |
|                      +--Watchlist | Problems | Transfers | Log--+
+----------------------+----------------------------------------+
```

Explicit endpoint activation reveals Details. Changed or invalid input is kept
until the user confirms Discard; Cancel is the initial/default action. Watch
membership, file navigation and Compare retain independent presentation state.
Neither a layout switch nor a Watch checkbox selects an endpoint or applies input.

The measurements and alternative layouts below describe the earlier audit, not
the current measured dimensions or a claim that every proposal is implemented.

## Earlier design study

The designer's audit for L-2 and T-1, 12 November 2026. It was asked for by the
owner: "everything takes the whole screen and it is all inefficient", and "look
at Eclipse and the other IDEs". Audited with the `qt-ui-design` skill.

**Sources.**
- **Our window:** screenshots of the real window, measured.
- **The IDEs:** their own documentation, and their source code where the
  documentation gives no numbers. The tool that read them cannot show images,
  so no screenshot of an IDE was looked at.

**How it was measured.** Pixels are logical pixels in a 1360 x 860 window,
measured to about 2 px. Screenshots taken at 150 % are divided by 1.5.

## Where the room goes today

Worst first. None of these breaks WCAG; they are about wasted room.

| # | Where | What takes the room | What is left |
|---|---|---|---|
| 1 | Viewer, a file open | Stacked above the content: menu 40, header 34, the dock's title "Viewer" 30, the dock's Watchlist / Viewer tabs 40, the files' tabs 40, the Values / Hex switch 40, then the Values header. Three rows that look like tabs, plus a title that repeats the current tab, take 150 px | The first value at 49 % of the window's height; about 11 rows |
| 2 | Watchlist | About 200 px of controls before the first row: a row of buttons, a status line, mode and interval, `Clear` alone on a row, a hint sentence, then the column titles | 18 of 65 rows |
| 3 | Device files | Transfers take up to 192 px of a 370 px dock, and the list sits in a tab behind Details | 2 rows of the list, and never the files and the selection together |
| 4 | Details | The empty state fills 370 px at start: "Select a Field", two buttons that are off, the same instruction twice, a footnote | Nothing useful |
| 5 | Device tree | Rows of 38 px with a 28 px box; a Field's name starts at 57 % of a 230 px dock; "DEVICE ENDPOINTS", the search and its `Clear` take 92 px, the footnote 57 px | 13 rows |
| 6 | Everywhere | Five type sizes on one screen (16, 14.2, 21, 12 and 11 px), three of them written into panels past `Type`. Rows of 28, 32, 38 and 40 px for the same kind of row. `Type.rowHeight` is used by none of the panels' lists | The skill allows three or four sizes |
| 7 | Trend | "TREND" inside the Trend dock, a footnote and a 40 px `Clear` | The plot gets about 180 of 378 px |
| 8 | Every dock | A card inside it: a `Pane` with a 10 px radius and 12 px padding, inside a dock that already frames it | 24 px lost in each direction |
| 9 | The top | The menu and the header take 74 px together. The connection is named three times: the selector, the chip and the status bar | The selector reads blank while connected, which is to be checked |

## How the IDEs do it

| IDE | Body text | Row height | Tabs and headers | What it offers |
|---|---|---|---|---|
| VS Code | 13 px | 22 px in the Explorer | Editor tab 35 px; 22 px when compact | An activity bar; primary and secondary side bars whose views are collapsible sections; editor groups, each with one tab strip; a panel below. A compact layout density since October 2026 |
| Visual Studio | 9 pt Segoe UI, about 12 px | Not published | Tool windows apart from the document well | Auto Hide leaves a tab at the window's edge. Tool windows may be docked in the document well. Up to 10 saved layouts on Ctrl+Alt+1..0. Reset Window Layout |
| JetBrains, New UI | 13 px Inter | 24 px; about 22 px in Compact Mode (from a user's report only) | A tool window's header (41 px) holds its tabs: title and tabs are one row | Icon stripes on three edges. Compact Mode lowers headers and toolbars and shrinks padding and icons; no published numbers |
| Eclipse | The system's font | Not stated | Stacks of views around an editor area | A minimised stack becomes a stack of icons at the window's edge. A perspective sets the views and their layout, and every perspective shares the same open editors. Reset Perspective |
| Qt Creator | Not stated | Not stated | Modes on Ctrl+1..8 | Left and right sidebars on Alt+0 and Alt+Shift+0, each of them splittable; output panes in every mode |

**What it means here.** Our body text is 16 px against their 12-13 px, and our
rows are 32-40 px against their 22-24 px.

What fits:
- **An editor area** with one tab strip, where the files open.
- **One row per tool window:** its title and its tabs share the row.
- **A side bar of collapsible sections:** the Device tree and Device files, and
  later P-1's project files.
- **Edge stripes or auto-hide** for the Log, Transfers, Batch and Compare.
- **Saved views on Ctrl+1..3.** S4-G's Measure, Files and Developer views are
  Eclipse's perspectives here: each view keeps the same open files and the same
  Watchlist, and "Reset this view" stands for Reset Perspective.

What does not fit:
- **An activity bar or a mode rail:** six panels do not need one, and it would
  cost 48 px of width.
- **A frameless title bar with the menu in it:** it is risky with the Windows
  frame. The menu and the connection go in one row inside the window instead.

**The docking library already has what this needs.** KDDockWidgets 2.5.1, as
built, offers:
- a central group for documents (`MainWindowOption_HasCentralGroup`);
- the title hidden while tabs show, with the buttons moving onto the tab bar
  (`Flag_HideTitleBarWhenTabsVisible`, `Flag_ShowButtonsOnTabBarIfTitleBarHidden`);
- auto-hide to a side bar (`Flag_AutoHideSupport`);
- our own QML for title bars and tab bars (`ViewFactory`).

## Three layouts for the owner to choose from

Anything can still be docked in the centre in all three.

**A. A workbench with an editor area.** The designer recommends this one.

```
File Edit View Device Help | Emulated device v [Connect] *Connected | tools | Read-only
+-Explorer-----+ Watchlist | values.bin * x | events.csv ----+-Trend---------+
|v Device      | Values|Hex  Live 1 s Hold  Find...            | plot          |
|  [ ] Voltage | measure.Voltage            230   f32          |               |
|v Device files|                                             +-Details-------+
|  telemetry/  |      (central group: any dock may go here)  | Voltage f32   |
+--------------+---------------------------------------------+---------------+
| > Log  > Transfers  > Batch  > Compare   (auto-hidden bottom stripe)        |
+ Emulated device . 65 watched                               errors 0 -------+
```

- The files and the Watchlist are tabs of one central group: one layer of
  tabs. Values / Hex becomes a switch on the file's own toolbar.
- The Explorer on the left holds the Device tree and Device files as two
  sections; P-1 adds the project's files.
- Trend and Details on the right; the Log and Transfers in an auto-hidden
  stripe at the bottom.
- **Trade-off:** the largest change. Each open file becomes a dock, so a saved
  layout must be restored with files that are no longer open; that is still to
  be verified.

**B. Views over today's docks** (S4-G only).

```
[Measure Ctrl+1] [Files Ctrl+2] [Developer Ctrl+3]
Measure:   Device tree | Watchlist          | Trend / Details
Files:     Device files| Viewer (files)     | Details / Transfers
Developer: Device tree | Batch / Compare    | Log (bottom)
```

- Each view keeps one layer of tabs.
- **Trade-off:** the Watchlist and a file sit side by side only when dragged
  there, and the task decides the view.

**C. Frames off only.**

- Today's arrangement. A dock's title moves into its tab row, and Device files
  moves under the Device tree.
- Two layers of tabs stay, explained as "panels" and "files".
- **Trade-off:** the least work, and no answer to the IDEs.

**The recommendation is A**, with B's views built on it later, as Eclipse's
perspectives sit over its editor area.

**The owner chose A, 12 November 2026.**

## Density and zoom (decided 12 November 2026)

The owner's word after slice 1's first shots: everything was still too big,
even at 100 %. Buttons were huge against their text, and every bar and frame
took too much room. The screen has to be used efficiently. That replaces the
16 px body floor this section first proposed. The designer settled the numbers
below with qt-ui-design and frontend-design.

**One scale, from the body.**
- Every size in `Telemetry.UX` `Type` is a rounded multiple of the body in
  pixels (`bodyPixels`). A zoom changes the body, and text and frames scale
  together.
- The default body is the system font × 10/9, at least 10 pt. That is
  13.3 px at 96 dpi, as in VS Code and JetBrains. It is set in points, so it
  follows Windows' text size.

| Token | Ratio | At 100 % (13.3 px) | Before |
|---|---|---|---|
| Row | 1.65 | 22 | 28/32/38/40 |
| Control (buttons, fields, tabs, dock title bars) | 1.8 | 24 | 30–40 |
| Chip that does nothing | 1.5 | 20 | 26 |
| Chip that can be pressed | control | 24 | 26 |
| Icon, tree indent | 1.2 | 16 | 20–24 |
| Check box (even, so it sits on whole pixels) | 2 × round(0.55) | 14 | 16/28 |
| Padding / spacing / group / tight | 0.45 / 0.3 / 0.6 / 0.2 | 6 / 4 / 8 / 3 | 8–16 |
| Corner radius | fixed | 3 | 2–10 |

**The zoom.**
- View › Zoom: Zoom in (Ctrl++ or Ctrl+=), Zoom out (Ctrl+−), Reset zoom
  (Ctrl+0).
- The steps are 80, 90, 100, 110, 125, 150, 175 and 200 %. Below 80 % the
  caption falls under 9.5 px.
- The status bar shows the percentage while it is not 100 %; a click resets
  it.
- No Ctrl+wheel: that gesture stays free for the file views.
- The zoom is saved per user (`view/zoom`), applied before the first window
  and live afterwards. The window's font and `Type.body` follow it, so
  menus, dialogs and the dock title bars do too.

**What carries it.**
- The client's TelemetryDark style holds compact Button, ToolButton,
  ComboBox, SpinBox, CheckBox, TextField, MenuBar, MenuBarItem, TabButton and
  ToolSeparator. Each is a control or a row high and sized from `Type`.
  Basic's 40 px backgrounds, 6 px paddings and its own MenuBarItem delegate
  are gone.
- The dock title bar and the dock tab bar are the program's own QML, loaded
  through a KDDockWidgets `ViewFactory`:
  - the title bar is a control high, with the title in caption DemiBold;
  - focus shows as a 2 px accent bar and the primary text colour;
  - Float and Close are always shown, muted, as 22 px targets;
  - tabs are as wide as their titles, left-aligned.
- About 220 raw margins, paddings and spacings in the panels became `Type`
  tokens.
- One `RowCheckBox` draws the box at the start of a tree or list row, so the
  Device tree and Device files read alike.

## The order of work

1. **Frames off.** The most room for the least risk.
   - telemetry-ux:
     - Away go the tree's "DEVICE ENDPOINTS" and its footnote, and Trend's "TREND" and its footnote (into the plot's tooltip).
     - Details' heading and its disabled buttons become one line.
     - Every size written into a panel moves onto `Type`, and every row onto `Type.rowHeight`.
     - Panels lose their cards: `framed: false`, DS-3.
     - The Watchlist's controls become one toolbar row: Read once, Start, the interval, and a `⋯` menu with the mode, Clear and the hint.
   - This repository:
     - KDDockWidgets' two title flags, and tabs 32 px.
     - Device files in its own dock under the tree, Transfers in its own dock.
   - **Gains:**
     - about 5 more Watchlist rows;
     - the tree from 13 to about 21 rows;
     - 46 px back in the Viewer;
     - about 64 px more for Trend's plot;
     - the Device files list from 2 to about 9 rows.
2. **Density (T-1).**
   - `Type` carries both sets, and View › Density switches them, remembered.
   - The dock title bar and the tab bar are drawn by our own QML (`ViewFactory`), sized by `Type`.
3. **The tree's watch boxes (the rest of T-1).**
   - A Field is watched as its box is ticked; a group's box has three states.
   - A status line with Undo.
   - The provider API is designed by the architect (below).
4. **The workbench (layout A).** Mostly this repository, after DS-2c:
   - the central group and files as docks;
   - the Explorer with its sections;
   - the auto-hidden stripe;
   - the menu and the connection in one row.
5. **Views (S4-G).** Measure, Files and Developer as saved layouts on Ctrl+1..3, with Reset this view.

## The watch boxes' API (architect, 12 November 2026)

Both providers, Dynamic and Static, get the same API:

```cpp
Q_PROPERTY(int watchRevision READ watchRevision NOTIFY stateChanged)
Q_PROPERTY(bool canUndoWatch READ canUndoWatch NOTIFY stateChanged)
Q_PROPERTY(int watchLimit READ watchLimit CONSTANT)
Q_INVOKABLE int watchState(const QModelIndex& index) const; // -1 no box, else Qt::CheckState
Q_INVOKABLE QVariantMap setWatchMany(const QVariantList& indexes, bool watched);
Q_INVOKABLE QVariantMap undoWatch();
```

**What a box shows.**
- A Field's box is Unchecked or Checked.
- A group's box counts only the Fields it can hold. It shows -1 (no box) when
  there are none, as for Commands and Services.

**How it stays cheap.**
- A coverage cache walks the tree once per reset.
- After that a box asks in O(1), and a change in the Watchlist costs one pass,
  well under 1 ms for 10,000 Fields.
- A delegate re-reads only when `watchRevision` changes.

**At the limit.** A group that does not fit the 1024-Field Watchlist changes
nothing, and the status line says how much room is left. Adding part of it
would leave the box at "some", and the next click would try again without end.

**Undo** lives in the provider, the only place that sees every change. It holds
one record, and it is off once anything else has changed the Watchlist.
(Superseded by UR-1, November 2026: the provider records steps into the
window's one history, `UndoHistory`, and one `UndoRouter` answers Ctrl+Z;
`undoWatch` and `canUndoWatch` are gone. See ROADMAP, UR-1.)

## Slice 1, frames off: the designer's spec (12 November 2026)

Sizes are logical pixels at 100 %. **[A]** marks what needs the architect.

**Type tokens.**
- The Comfortable values now: `rowHeight` 28, `controlHeight` 30,
  `chipHeight` 26.
- New tokens: `padding` 8, `spacing` 6, `groupSpacing` 12.
- Compact and View › Density come in slice 2.

**Watchlist: one toolbar row of 30 px.** It does not scroll, its sides are
`Type.padding` and its gaps `Type.spacing`.

```
[Read once] [Start]  Every [1 s ▾]   ReadMany complete - 65 Fields  [⋯]
Name                                 Value   Status              24 px, sticky
measure.Voltage                        230     •            ×    28 px rows
```

The row, left to right:
- **Read once.** Tooltip "Read every watched Field once".
- **Start / Stop.** Accessible names "Start polling" / "Stop polling".
- **The interval.** "Every" in caption, then a list:
  - "Continuous" (only when the minimum is 0), 0.1 s, 0.25 s, 0.5 s, 1 s, 2 s,
    5 s, 10 s, 1 min;
  - a stored value outside the list shows as "Every %L1 ms";
  - off while polling;
  - the hint becomes its tooltip.
- **Then:**
  - a filler;
  - the status in caption (`statusShown`, false in the client, whose status
    bar already says it);
  - ⋯ (icon `more`).

The ⋯ menu:
- Watch the selected Field;
- the two read modes, ReadMany / FieldRead (exclusive, off while polling);
- "Clear the Watchlist…", which asks "Remove all %L1 Fields from the
  Watchlist?" with "Remove all" / "Cancel". **[A]** Undo would replace the
  question if `clearWatch` joins `undoWatch`.

Below the toolbar:
- **The write outcome:** one caption line, only when there is one.
- **The column header:** sticky, 24 px. Name 38 % (140-280 px), Value fills
  the rest in `Type.fixedFamily`, Status 96 px (a dot when OK, the problem in
  `warning` otherwise), × 28 px on hover, focus or the current row.
- **Empty:** "Tick Fields in the Device tree to watch them."

At narrow widths the row gives way in this order:
- the status hides below 480 px;
- "Every" hides below 380;
- rows take two lines below 360;
- Read once moves into ⋯ below 320.

**Trend.**
- **No heading and no footnote.** The footnote becomes the plot's tooltip:
  "Time is this computer's, not the device's. The last 512 readings."
- **One row:** the Field selector, which fills the width up to 360 px and
  reads "Choose a watched Field" when empty, then a flat Clear.
- **The empty states,** one centred line in the plot:
  - "Watch a Field to plot it.";
  - "Choose a Field above.";
  - "No readings yet. Read once or Start.";
  - "This Field is no longer watched."

  These need `TrendHistory` to tell the cases apart, a small change in the
  library.
- **Sizes and colours:** the canvas labels at `Type.caption`, its colours from
  roles. TrendContent's minimum height goes from 300 to 200.

**Details.**
- **Nothing selected:** one centred line, "Select a Field, Command or Service
  in the Device tree."
- **Selected:** the name in body with `headingWeight` and Edit / Refresh
  beside it; under it one caption line with the path, and **[A]** the type and
  access once a `selectionDetail` exists.
- **The buttons:**
  - a Command: "Execute once"; a Service: "Call once";
  - while editing: Cancel and Apply, with Apply's tooltip "Write once, then
    read the device again".
- **The 11 px footnote goes:**
  - Refresh's tooltip says "Read the device again. The values shown are from
    the last completed read.";
  - the caption line carries the draft's, the Command's or the Service's note.

**Every panel.**
- **In a dock** (`framed: false`): no card. Toolbars and text get
  `Type.padding`; lists run edge to edge.
- **Sizes and colours:**
  - 21 px becomes body with `headingWeight`;
  - 12 and 11 px become caption;
  - "monospace" becomes `Type.fixedFamily`;
  - raw colours become roles (a value is `textPrimary`: data, not a status).

**The client.**
- **Docks:** KDDockWidgets' `Flag_HideTitleBarWhenTabsVisible`,
  `Flag_ShowButtonsOnTabBarIfTitleBarHidden` and
  `Flag_AllowSwitchingTabsViaMenu`.
- **Tabs:** 32 px high, with padding 12, a minimum width of 80, caption type,
  DemiBold when current and a 2 px underline.
- **Device files:** a dock under the Device tree.
- **Transfers:** split out of Device files into a `DeviceTransfersPanel` and a
  dock of their own at the bottom, beside the Log. Both start closed.
  Transfers open by themselves when a Download or a Write starts, and never
  close by themselves.
- **The saved layout:** the file is renamed, so an old one falls back to the
  new default.

**Checked against** screenshots at 150 % of the window not connected, with 65
Fields watched, with a file open, with a Download running, with the Watchlist
dock at 320 px, and of Details with a Field selected.

**Sources:**
- [VS Code user interface](https://code.visualstudio.com/docs/editing/userinterface)
- [Visual Studio window layouts](https://learn.microsoft.com/en-us/visualstudio/ide/customizing-window-layouts-in-visual-studio)
- [JetBrains New UI](https://www.jetbrains.com/help/idea/new-ui.html)
- [Eclipse perspectives](https://help.eclipse.org/latest/topic/org.eclipse.platform.doc.user/concepts/concepts-4.htm)
- [Qt Creator modes](https://doc.qt.io/qtcreator/creator-how-to-switch-between-modes.html)

## Decided next (12 November 2026)

### Qt: the newest supported LTS

**The owner's rule:** the SDK, UX and client target the newest Qt release that is still supported. Today that is **Qt 6.12 LTS**, released on 30 September 2026 and maintained for five years.

**What goes:**
- the Qt 6.4 floor, which Ubuntu 24.04's apt set;
- every workaround that floor forced, such as hand-made multi-selection in a TreeView (built in from 6.6) and a module importing itself for its own C++ types.

**CI:** CI installs Qt instead of taking it from apt.

**This work comes first**, so the slices below are written for 6.12 alone.

### Device files: selection instead of check boxes

The designer and the architect agreed.

**Gestures:**
- Ctrl+click and Shift+click, Shift+arrows, Ctrl+A, Esc, Ctrl+Space;
- Enter opens the selection and expands a selected folder.

**The header row and the menu:**
- One header row reads "10 files", or "3 selected · 1.0 MiB" while something is selected.
- Download and Refresh are pictograms in that row.
- The context menu acts on the selection.

**The model:**
- The selection lives in `DeviceFilesModel`, keyed by path, so it survives Refresh.
- New API: `selectedCount`, `selectedBytes`, `selectedPaths`, `select`, `selectOnly`, `toggleSelected`, `selectIndexes`, `selectAll`, `clearSelection` and `selectedFiles`, with the role `isSelected`.
- The marks go. `markAll` and `selection()` stay one release as wrappers.
- An Open's Transfers row leaves by itself when it ends, unless it ends with a note.

**As built (13 November 2026), after the designer's and the architect's reviews:**
- **Files only, no folder key.** The plan's "a folder's key is its path plus /" was weighed against the designer's rule that a folder row never takes the selection fill; the architect agreed the simpler form has no defect. A folder stands for its files: clicking it selects its readable files, Space on it takes them all away when all are selected and selects them otherwise, and it shows how many of its files are selected in a pill (`selectedInside`, with `readableInside` for "(2 can't be read)").
- **Readability apart from selection.** Any file can be selected by a click; Select all, a folder and Space on a folder take readable files only. `selectedReadable` is what Download takes, and Download says what it skips.
- **One announcement per gesture.** Each call emits `dataChanged` for the rows whose state moved and their folders, and one `selectionChanged`.
- **The anchor is a path**, resolved to a row at Shift time; hidden or gone, the range starts from the current row. A Shift range is the rows shown: an unfolded folder adds nothing, a folded one its readable files.
- **The view's own selection stays off** (`TableView.SelectionDisabled`): it takes Ctrl+click for itself. One tap handler reads the keys held from its own point.
- **The look:** `Theme.stateSelectedInactive` (#1d404b) while the list does not have the keyboard, the folder's pill quiet with it; the current row's frame inset a pixel; a file that cannot be read dimmed, with its access letters explaining why (the subsequent format-icons slice replaced the lock); Properties placed from its own laid-out size, never over its row.
- **The menu's hidden items are disabled too**, each enabled only for its own kind: the arrow keys reach a hidden item and Enter would run it.
- **The Open row leaves** right after `finished()`, found again by a job id that is never reused - not by its row or its address, which a `finished()` handler that clears the list and starts another Open would hand to the new job.
- **Not covered by a test:** an unreadable file in the library's tests (its device has none; the client's demo device has one, `session.bin`).

### The bottom panel: Problems, Transfers, Log

**The designer's views:**
- Three views, in this order: Problems, Transfers, Log. None opens by itself. Eclipse's Progress, VS Code's Problems and Visual Studio's Error List are the models.
- **"Bottom" is only where they start** (the owner, 13 November 2026). Each is an ordinary dock like every other panel: dragged to any side, tabbed with any group, floated onto another screen; the layout is kept across restarts and View › Reset layout brings the default back. A status-bar count raises its view wherever it is docked, and each perspective (Ctrl+1..3) keeps its own placement.
- **The status bar:**
  - a progress item while transfers run, which opens Transfers;
  - the Problems count, ⊗ errors and ⚠ warnings, replacing "errors N";
  - the zoom item.
- **Problems:**
  - a failed transfer;
  - an unresolved write conflict;
  - a lost connection;
  - a descriptor or identity problem;
  - unreadable watched Fields, as one grouped row.

  A row resolves itself when its cause ends.
- **The Log** keeps the full history, with a filter, Copy, Save as… and Clear.
- **What is not a job:** polling, connecting, Read once and Batch keep their own indicators.

**The architect's models**, in the UX library, on the GUI thread. Each source gets one adapter, so nothing reports twice.
1. `LogModel`: severity, source, time, text; 2000 entries at most. `window.logEvent` and `newestLogEntry()` stay as wrappers.
2. `Problems`: keyed `raise` and `resolve`, plus `resolveScope("device")`. A new problem writes one Log line, a repeat none. `SessionProblems` comes first.
3. `Jobs`: id, kind, title, progress, state, cancel and retry. `TransferJobs` comes first, with a stable `IdRole` in DeviceFileTransfers.
4. The remaining adapters for the session, the provider and the Watchlist.
5. The designer's panel itself, and the tests that move with it.

**Sources:**
- [Qt 6.12 LTS released](https://linuxiac.com/qt-6-12-lts-released-with-qml-hot-reload-gpu-accelerated-canvaspainter/)
- [Qt 6.12 release plan](https://wiki.qt.io/Qt_6.12_Release)
- [Visual Studio: notifications and progress](https://learn.microsoft.com/en-us/visualstudio/extensibility/ux-guidelines/notifications-and-progress-for-visual-studio?view=vs-2022)
- [Visual Studio: Error List](https://learn.microsoft.com/visualstudio/ide/reference/error-list-window)
- [VS Code: status bar](https://code.visualstudio.com/api/ux-guidelines/status-bar)
- [Eclipse: background progress](https://wiki.eclipse.org/FAQ_How_do_I_show_progress_for_things_happening_in_the_background%3F)
- [JetBrains: background processes](https://plugins.jetbrains.com/docs/intellij/background-processes.html)
- [Qt Creator: output panes](https://docs.huihoo.com/qt/qtcreator/10.x/creator-output-panes.html)

### The designer's review of the window fixes: what is left (12 November 2026)

Done in the same slice: the Watchlist (status words, two-line narrow rows, the
title that folds it, Clear asking with Cancel focused, the interval's tooltip
while polling, Other… in ms with its unit, the ⋯ menu as wide as its items),
one name for a dropped connection with one accent Reconnect, the style's own
Dialog, the polling chip in the Watchlist's words, "No errors", the Device
tree's line while not connected, the chevrons in one column, Trend's list off
while nothing is watched.

Left for later, in this order:
1. **The Watchlist's status line in the client, problems only.** Done for the
   one problem that needed it: while the device cannot read with ReadMany and
   FieldRead is not chosen, the advice shows under the toolbar in the warning
   colour even in the client, which hides the routine status. Every other
   problem waits for the providers to say which status is one (a kind beside
   `watchStatus`), not a guess from the words.
2. **Advice in the menu's own names:** done - "This device can't read several
   Fields at once: choose Read each Field with FieldRead in the Watchlist's
   menu, or reconnect with TRM1 discovery." In words, not "⋯ ›": a glyph from a
   fallback font made the line taller than the layout had measured it, and the
   last line was cut.
3. **The interval while polling:** applied live where the provider can.
4. **Menus checked on screen:** done for the Device files checks - each menu
   open in a window of its own is saved beside the window's picture.
5. **Values:** a change marked by a 2 px accent bar or the info colour for one
   cycle, since a green dot means OK in the Watchlist; the Value title
   right-aligned over its numbers; Live / Hold become the Watchlist's Start /
   Stop / Every.
6. **Write and Save dialogs:** a no-break space between every number and its
   unit ("1.0 MiB" never splits); "Unsaved edits are saved on this computer
   first."; "Without saving, your edits are lost. The file on the device is not
   changed either way."
7. **Properties:** in Details (item 6 of the list), or at least anchored at its
   row with a border and a shadow.
8. **Transfers:** Clear finished in a fixed bar; rows a row high (22 px).
9. **The accent spent once:** a selected segment (Table, Values) as the
   selection fill with a 2 px accent underline, so primary buttons alone are
   filled with the accent.
10. **Document tabs apart from dock tabs:** no fill, a 2 px accent underline on
    the active one.
11. **The status bar:** "Select an endpoint" goes; nothing shows when idle.

### The window polish and its review (13 November 2026)

Done: items 5 to 11 of the list above - sizes that never break, the dialogs'
words, nothing in the status bar when idle, the Transfers bar fixed and its
rows a row high, Values and Descriptor on one caption line, Values with Start
/ Stop and Every and a change marked by a line along the row's edge in the
info colour, one accent line on the screen (the current file tab's: a dock's
tab is its fill, a chosen segment the selection's quiet fill), Properties
beside its row even when the row had scrolled away, the Device files titles
on an opaque strip.

Waiting:
1. **The Watchlist's words in the status bar:** "4 watched · not started",
   "4 watched · last read 10:04:00", not "ReadMany; not started" and
   "ReadMany complete - 4 Fields".
2. **Download's chord:** Ctrl+S downloads while Device files has the keys and
   saves in the Viewer; Download gets no chord, or one of its own.
3. **No-break spaces still missing** in "about 5 s left" and in the
   interval steps ("0.5 s").
4. **Continuous in Values** waits 200 ms between reads; in the Watchlist it
   waits none. One word, two meanings - to settle with the designer.
5. **Tests:** Properties above its row and for a row scrolled away; the
   Values change mark; `documentTab`.
6. **Done (13 November 2026), with 9:** icons by format in Device files (the
   owner: "the main thing is icons by format, so it is clear what the file
   is"; then "make them at once, beautifully, with the designer"). As built:
   the designer's set in `ToolIcon`, `Theme.fileProgram` for the program's
   own files, the Kind column from 360 px, and access as three letters at
   every width - `s` for a file the device keeps across a restart (the
   owner: "and how is a file that is saved shown?"). The lock is gone from
   the rows; DEVICE_FILES.md has the whole. The plan as it was: a
   pictogram before each file's name for its format - table, text, binary -
   and a special one for a file a codec reads, and for the files the program
   itself uses (the descriptor, identity, session, the Values files). Painted
   with `ToolIcon`, as the other pictograms are, so a host needs no SVG
   plugin; the designer draws the set and says how a used file differs from
   one a codec merely reads. The same set settles the unreadable file's
   lock (kept for now, the owner, 13 November 2026): elsewhere a lock means
   read-only, the opposite; a crossed-out eye is the alternative.
7. **One file's download keeps its device folder too** (the owner, 13
   November 2026): several files land under their device paths in the chosen
   folder, and an Open's copy under its path in the device's folder; one file
   offers its name alone in the device's folder. The save dialog could open
   in that file's own device subfolder (`logs/` for `/logs/events.csv`), made
   when missing.
8. **Show in folder once** (designer, 13 November 2026): Transfers repeats
   the underlined "Show in folder" on every saved row. Show it on the hovered
   or current row only, or once in the bar when every file went to one folder.
9. **Done with 6.** Access on every file, compactly (the owner, 13
   November 2026; then: a file can also be written, so letters alone may not
   be clear - the format icons come first): letters
   as Linux writes them - `r-`, `rw`, `-w`, `--` - or another short mark, on
   every row. Today the Access column says it in words ("read, write") and
   hides below 360 px, leaving only the dimmed row and the lock; a column of
   two letters fits a narrow dock. To decide with the designer together with
   the format icons (6): the letters' column, their tooltip in words, and
   whether the lock stays once `--` says the same.

### Project files (P-1): the designer's layout (12 November 2026)

- **One Files panel, two sections:** Project and Device, as VS Code's Explorer
  and JetBrains' Project window. A drag from Device to Project downloads; the
  other way writes to the device.
- **Section headers:** 22 px, collapsible, a chevron, "Project" with the
  project's name muted (its tooltip: "bench-a.tproj in C:\measurements\bench-a"),
  then a count. Actions show on hover or focus: Show the project file in its
  folder and Refresh for Project; Download marked and Refresh for Device.
- **Height:** two open sections share it through a splitter; a collapsed one
  shrinks to its header at the bottom.
- **Defaults:** Project open. Device open while connected, otherwise collapsed
  with "Not connected" in its header. Remembered per project.
- **No project open:** the Project section says "Open a project to keep files
  and recordings.", lists three recent projects and offers New project… and
  Open project….
- **Hidden:** the root `.telemetry/` and the project's own `.tproj`.
- **The saved state** (watched Fields, layout, open files) comes back when the
  project opens and is not shown as files.

### What instrument and data tools do better (designer, 12 November 2026)

**The ten to adopt, in order.** These come after the Qt 6.12 move. **[A]** means model work.
1. **Actions and a locator.** Every command is an Action, used by the menus, the toolbar, the shortcuts and a Ctrl+K locator with prefixes. The locator follows Qt Creator's and VS Code's.
2. **Real columns** in the Watchlist, Device files and the Viewer table. They resize and sort, with a `HorizontalHeaderView` (Modbus Poll, Wireshark).
3. **The Watchlist as a measurement table:** Value, Unit, Min, Max, Age, and a mark on change (Grafana, Serial Studio, MQTT Explorer). **[A]**
4. **Write in place:** a prepared value per row, then Write all (CODESYS). **[A]**
5. **Trend on Qt Graphs:**
   - wheel zoom, drag pan;
   - Hold and scroll back;
   - one cursor read-out for every series;
   - a legend table with last, min and max (Saleae, Grafana).
6. **Drag from the tree** onto the Watchlist or Trend (MCUViewer).
7. **Values and Hex selection linked** both ways (Wireshark).
8. **A number format per row:** decimal, hex or binary (Modbus Poll).
9. **CSV export** of the Watchlist and of Trend (Serial Studio, MCUViewer).
10. **Views as profiles** on Ctrl+1..3 (Wireshark, Visual Studio).
11. **Watch by name** (the owner, 12 November 2026, for later): an empty last row in the Watchlist where a Field's name is typed, completed from the Device tree, and Enter watches it (Visual Studio's Watch window, Eclipse's Expressions). Until then a Field is watched by its box in the tree, found with the tree's search.

**What the popular tools do better than this layout today.**
- **Panes are linked.** Selecting a Watchlist row should show it in Details and highlight it in Trend.
- **Plotting is direct:** a drag, or the legend.
- **Writing happens where the value is.**
- **Columns are real.**
- **Every action is in one searchable list.**
- **Every empty panel says in one line what to do next.**

**Sources:**
- [Qt Creator locator](https://doc.qt.io/qtcreator/creator-editor-locator.html)
- [Grafana time series](https://grafana.com/docs/grafana/latest/panels-visualizations/visualizations/time-series/)
- [Saleae navigation](https://www.saleae.com/support/logic-software/viewing-and-analyzing-data/navigating-the-software)
- [MCUViewer](https://github.com/klonyyy/MCUViewer)
- [Serial Studio](https://github.com/Serial-Studio/Serial-Studio)
- [CODESYS Write Values](https://content.helpme-codesys.com/en/CODESYS%20Development%20System/_cds_cmd_write_values.html)
- [Modbus Poll manual](https://www.modbustools.com/mbpoll-user-manual.html)
- [Wireshark packet bytes](https://www.wireshark.org/docs/wsug_html_chunked/ChUsePacketBytesPaneSection.html)
- [Visual Studio window layouts](https://learn.microsoft.com/en-us/visualstudio/ide/customizing-window-layouts-in-visual-studio)
- [MQTT Explorer](https://mqtt-explorer.com/)

### How the popular programs are built (architect, 12 November 2026)

These slices come after the Qt 6.12 move.

**Implementation checkpoint, 13 November 2026.** The client now has an internal
`WorkspaceViews` registry: one list supplies dock titles, View menu entries and
named panel activation. The existing docks and their persistent ids remain in
place; this is not yet a public UX extension API or a dynamic dock factory.
`WorkspaceActions` shares the window's commands between menus, toolbar buttons
and keyboard shortcuts. Contextual file-editor commands still belong to their
views. The MenuItem style draws the Action's native shortcut text.

The typed Log and Problems models, their panels and transfer ids are in use.
Transfers still reads DeviceFileTransfers directly; no speculative Jobs model
was added. Native tests cover keyboard activation, disabled commands, opening
every registered view, files-only connections and QML warnings. Saved
perspectives are implemented by the host's `WorkspaceState`: Measure, Files and
Diagnose reuse all twelve static docks and keep independent saved placements.
Ctrl+1..3 and View's Perspective actions share the same commands. Reset affects
the current perspective only. The selected perspective is an application
preference scoped to the layout file; it is not a project or connection profile.

Layout files are published with checked `QSaveFile` writes. A switch saves the
outgoing arrangement first and keeps an in-memory rollback while restoring its
target; failure leaves the previous perspective selected and raises one current
Workspace warning. Startup restores saved window geometry. Switching and Reset
keep the current geometry where the target panels' minimum size permits it.
The existing Viewer still pauses/resumes a user-enabled Live view with its
visibility; perspective switching adds no mutation or new client.

The host's command palette (Ctrl+Shift+P, also in View) searches the existing
window Actions and named panels. Its rows borrow the same Action objects as
menus and buttons, including their current text, checked and enabled states.
Unavailable commands remain discoverable with a reason. Panel activation goes
through `WorkspaceViews.show()` and never toggles an already open panel closed.
Filtering and moving the selection perform no operation. Activation closes the
palette before dispatch and rechecks the current Action state.

This small host-only catalog uses a filtered projection of its existing QML
objects. It adds no public registry or native model just to represent 27 rows.
The public UX registries and layout A's per-document editor area remain separate
slices. These perspectives arrange the existing Viewer; they do not create a
dock for every open file. Contextual Viewer editing commands remain with their
views; the palette does not yet replace those commands.

1. **`Commands`, one action registry in UX.**
   - It borrows Qt Creator's ActionManager contexts and VS Code's `when` clauses.
   - Each panel registers Qt Quick `Action`s, and menus use `MenuItem { action: … }`. In 6.12 the MenuItem shows the shortcut, so "\tCtrl+O" and the separate `Shortcut`s go.
   - `activeContext` follows the focused view, which settles Ctrl+S, today Save in the Viewer and Download in Device files.
   - Registered with `setExternalSingletonInstance` (6.12).
2. **`Views`, a registry of docks.**
   - It borrows the Eclipse e4 part descriptors and VS Code's view containers.
   - It generates the docks, the View menu and `showPanelByName` from one list. The ids stay, so saved layouts still restore.
3. **The bottom panel:** `LogModel`, then `Problems` with `SessionProblems`, registered as views.
   - Separate typed models, as VS Code's DiagnosticCollection and OutputChannel are. No string-topic event bus.
   - Jobs waits until a second kind of job exists; Transfers reads DeviceFileTransfers directly.
4. **Perspectives:** Measure, Files and Diagnose on Ctrl+1..3, each its own LayoutSaver file, with Reset perspective.
5. **A command palette:** Ctrl+Shift+P over `Commands`, filtered with `SortFilterProxyModel` (6.12).
6. **The sample pipeline**, from Serial Studio's design:
   - `SampleHistory`: a ring buffer per Field, written where the provider stores a result;
   - min and max per pixel column over the visible window;
   - a display tick of about 30 Hz, never once per sample.

   **Trend draws on Qt Graphs** (`QXYSeries::replace` with the reduced points). The architect proposed an LGPL-only `TracePlot`; the owner ruled licences out, so Qt Graphs is taken for its axes, zoom, pan and hover. A small scene-graph line item draws the sparklines in Watchlist rows. `TrendHistory` stays as a wrapper until removed. `WatchlistModel` stays hand-written. The new simple list models (Log, Problems, Commands, Views) use `QRangeModel`.
7. **Extension points for other hosts:**
   - codecs, which exist;
   - `Views`;
   - `Commands`;
   - a `SampleFrame` source: a time column and value columns with units, as in Grafana's data frames.

   Plugins are host code linked statically, never loaded at run time, with a version macro on the API. An example host in `examples/` shows all three.

**Factory boundary:** these perspectives need no dock factory because all their
static docks exist before restoration. A future layout with independently
created document docks must establish its missing-dock factory and file-lifetime
contract separately.

**Sources:**
- [Qt Creator ActionManager](https://doc.qt.io/qtcreator-extending/core-actionmanager.html)
- [VS Code when clauses](https://code.visualstudio.com/api/references/when-clause-contexts)
- [Eclipse 4 modeled UI](https://wiki.eclipse.org/Eclipse4/RCP/Modeled_UI)
- [JetBrains tool windows](https://plugins.jetbrains.com/docs/intellij/tool-windows.html)
- [Serial Studio](https://github.com/Serial-Studio/Serial-Studio)
- [Grafana data frames](https://grafana.com/developers/plugin-tools/key-concepts/data-frames)
- [Wireshark dissection](https://www.wireshark.org/docs/wsdg_html_chunked/ChapterDissection.html)
