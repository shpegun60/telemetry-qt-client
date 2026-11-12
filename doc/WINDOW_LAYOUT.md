# The window's layout against the IDEs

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

## Density

| Token | Today | Comfortable (the new default) | Compact |
|---|---|---|---|
| Body | 16 | 16 (12 pt) | 14 (10.5 pt) |
| Caption | 14.2 | 14 | 12.5 |
| Heading | 20.25, and 21/12/11 written into panels | 18 | 16 |
| Row | 28/32/38/40 | 28 | 24 |
| Control | 32 | 30 | 26 |
| Chip | 30 | 26 | 24 |
| Tab and dock header (one row) | 30 + 40 | 32 | 28 |
| Status bar | 28 | 26 | 24 |
| Tree indent | about 20, plus a 28 px box | 16 | 14 |
| Watch box (24 px target) | 28 | 16 | 14 |
| Panel padding | 12, plus the card | 8, no card | 6 |
| Spacing | 12 | 6 (12 between groups) | 4 (8 between groups) |

**Why the default changes, and how far.**
- The default gets denser in rows, controls and frames. Most of the waste is
  frames and stacked controls, not the font.
- Body text stays 16 px in Comfortable: the skill sets a 16 px floor on the
  desktop. Compact's 14 px is the smallest to ship; the IDEs' 12-13 px would
  break that floor.
- Every target stays at least 24 px (WCAG 2.5.8).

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

**Sources:**
- [VS Code user interface](https://code.visualstudio.com/docs/editing/userinterface)
- [Visual Studio window layouts](https://learn.microsoft.com/en-us/visualstudio/ide/customizing-window-layouts-in-visual-studio)
- [JetBrains New UI](https://www.jetbrains.com/help/idea/new-ui.html)
- [Eclipse perspectives](https://help.eclipse.org/latest/topic/org.eclipse.platform.doc.user/concepts/concepts-4.htm)
- [Qt Creator modes](https://doc.qt.io/qtcreator/creator-how-to-switch-between-modes.html)
