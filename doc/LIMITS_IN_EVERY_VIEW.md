# VL-3: the device's limits made convenient wherever a value shows

Designer's spec, 12 December 2026. ROADMAP VL-3. The owner decided every
recommendation of §12 the same day, and it was built the same day: VL-3a to
VL-3g in telemetry-ux #192 and #193; VL-3h, R2 in the Batch pane, Problems'
grouped warning (Q1) and a number typed with its unit (Q2) in telemetry-ux
#195 and this repository; the Plot's limit lines with the Watchlist's Limits
(§9, Q3) on 13 December in telemetry-ux #207; units on Service responses
(§5.8, Q7) the same day, over telemetry-sdk #115, in telemetry-ux #208. The
audit below describes the state before it was built.

Read from:
- telemetry-ux at 1a230ff (VL-2, the step), on top of 777438a (UX-8).
- telemetry-qt-client at 67292c1.
- Screenshots rendered by the client's `tests/run_all.py` and telemetry-ux's
  `tests/qml_layout` suite (offscreen, Qt 6.12).
- The string ids (E, H, D, O, R, C, L, B, P, T, A) are those of the VL-1 design.

Skills loaded and cited:
- `qt-ui-design`: the audit, §0 context, §1 principles, §1.3 keyboard, §1.4 colour, §2 WCAG, §5 severities.
- `frontend-design`: the look, restraint and the words.
- `dataviz`: Plot and Trend (axis, lanes, chips, Measure, reference lines, text tokens).

Every decision carries a tag. The table in §14 maps check to decision.

## 0. Context [qt-ui-design §0]

- **Platform and display.** Windows and Linux desktop, from about 820 x 620 up. The dark Qt Quick engineering IDE look, `Theme` and `Type` only (Basic style for the value editor).
- **Text size.** Body 13.3 px at 100 %, zoom 80-200 %. Caption is `Type.caption` (body / 1.125).
- **Users.** Firmware and test engineers at about 60 cm, using a mouse and the keyboard. Keyboard-complete operation is required. English through `qsTr`, left to right.
- **Content priority on a value row:**
  1. the value;
  2. its unit;
  3. its state (beyond the range, refused, held);
  4. its range, step and default;
  5. its type.
- **Widths that matter:**
  - 280 px: a narrow side dock (Device tree, Details, Watchlist at the 820 px window);
  - 420 px: a normal side dock;
  - 1,200 px: the Watchlist or the Plot spread across the bottom.

## 1. What the audit found (summary)

Severity follows [qt-ui-design §5]: **Critical** breaks a core rule or WCAG, **Warning** is friction, **Opportunity** is an enhancement.

The ROADMAP row VL-3 and the brief are partly out of date:
- **The Viewer has some of it.** VL-1 (7b191f7) gave it the unit, the warning ink and the words in a tooltip.
- **The Batch's request editors have all of it.** They are Details' `EndpointPanel` over a `ValueModel` with `setLimits` (`DynamicBatch.cpp:999-1001`).
- **What the Batch lacks is the "+" row and Execute.** Neither checks the range.

Critical:
1. **Three send paths skip the range.**
   - **The Batch "+" row** encodes only the type (`DynamicConfiguratorProvider.cpp:2736-2771`, `setValues`).
   - **Watchlist "Write the saved value"** goes to `writeWatch` (`:5167`), which has no range check. Only the editor's preview checks (`:4342`).
   - **Batch Execute** sends whatever the items hold.

   So "the client checks before sending" holds only for typed edits.
2. **A device-range crossing in the Watchlist is muted, or carried by colour alone.**
   - The Status word "Above range" is drawn in `muted` ink, because the colour tests only `problem || beyond` (the user's Limit) and never `rangeBeyond` (`WatchlistPanel.qml:3553-3555`).
   - When Status becomes its glyph (narrow docks), the glyph is the neutral "·" (`:3577-3580`).
   - At 280 px the only cue left is the value's warning ink.
3. **The Viewer marks a value beyond its range with colour alone.** It uses warning ink plus words in a hover tooltip, and no glyph (`ValuesRow.qml:123-129`).
4. **The unit is never spoken.**
   - `value_limits::spoken` (A1, `ValueLimitsWords.hpp:533-537`) has no caller.
   - The Watchlist row's accessible name says "312.4" (`WatchlistPanel.qml:2901-2912`).
   - Details' row description says the bare value (`EndpointPanel.qml:1090-1094`).
   - The ValueCell's unit label is `Accessible.ignored` (`ValueCell.qml:498`).
   - The Viewer and the Measure row say it bare too.
5. **A closed Details cell never shows its range, step or default.**
   - The name tooltip is the path and the type detail (`EndpointPanel.qml:1129-1133`).
   - The value tooltip is the value when cut (`ValueCell.qml:560-563`).
   - So a read-only member, a response, or any value while changes are off (the default) shows its limits nowhere in Details. A scalar Field's header line is the one exception.

Warning:
1. **Three different value columns.** The Device tree and the Viewer glue the unit to the digits ("230 V" beside "0"), so digits no longer stand on one edge (`EndpointTreeRow.qml:225`, `ValuesRow.qml:124`; screenshot `details-ui/tree-table-900.png`). Details and the Watchlist use the unit slot.
2. **Four different beyond marks:**
   - Device tree: a glyph glued left of the digits, so it moves with every reading (`EndpointTreeRow.qml:511-518`).
   - Details: a glyph on line 2.
   - Watchlist: the Status column.
   - Viewer: none.
3. **The unit shows beside "–" and beside a held text** in Details and the Batch pane. `unitLabel.visible` tests only the slot width (`ValueCell.qml:489`); the Watchlist tests `plain !== "–"` (`WatchlistPanel.qml:3301-3302`).
4. **Up and Down in an open editor without a step are handed on** (`ValueCell.qml:788-789`). Qt's TextInput passes unmodified Up and Down to its parents.
   - In the Watchlist the list ignores keys while a row is edited (`WatchlistPanel.qml:2464-2466`), so nothing happens.
   - In Details' `TableView` it is **not established** what happens: the current row may move under the open editor.
5. **A step can move against its key.** A result past the range is clamped to the nearer bound (`ValueLimitsWords.hpp:420-424`):
   - Down from 50 with range 100..10000 gives 100, a rise.
   - Up from a reading of 312.4 with range 0..300 gives 300, a fall.
6. **The Plot carries no unit on the shared axis, the stacked lane names, the Measure figures or the CSV header** (`TraceView.cpp:2677-2695`, `:1016-1040`). Measure is half-done: "Newest" and Δ carry the unit inline, Min to Std dev do not, so one row mixes the two forms (`TracePlot.qml:1014-1024`).
7. **No branch Reset in Details or the Batch pane** (R2 not built: `DefaultTextRole` is for scalar rows only, `DynamicModels.cpp:2466-2467`). Since requests now start at the defaults (UX-8), going back after edits means one value at a time.
8. **Folded summaries drop units everywhere:** Device tree, Details, Watchlist Tree, Viewer. Examples: "{Gain 1, Enabled true, …}" in `tree-table-900.png` and "{Gain 1.5, Enabled true}" in `watch-tree-folded-480.png`.
9. **The Watchlist's own Limits** (S4-H): the form shows no unit and not the device's range, and its Status word "Above 50" has no unit (`WatchlistPanel.qml:1202-1204`, `:3777-3860`).

Opportunity:
1. **A Service response shows no units.** `responses.setLimits({}, …)`, because "no path names its values" (`DynamicConfiguratorProvider.cpp:1282-1286`). That needs an SDK lookup (Q7).
2. **The choice list does not mark the default** (R7 not built, `ValueCell.qml:453-466`).
3. **Details' header line puts the byte size before the range**, so at 280-420 px the range elides first (`EndpointPanel.qml:157-175`).
4. **The Viewer's TSV has no unit column** (`ValuesContent.cpp:1324`, `:1346`). The Watchlist's Copy as table has one.
5. **Problems says nothing** when a watched reading leaves its device's range (`SessionProblems.cpp:43-62`; client `Main.qml` raises only workspace, project, watch-config, transfer and history problems).
6. **The Trend shows no units** until recordings keep them (CL-3). `RecordedTraces` never calls `setUnit`; correct by VL-1's rule, but worth saying in the Trend.

What is right and stays:
- The words file `ValueLimitsWords.hpp`: one source for every sentence.
- The refusal before sending in every editor: error border, line 2 and announce.
- The unit slot in Details and the Watchlist (`value-limits-details.png`, `value-limits-watchlist.png`: units at one x, digits on one edge).
- The Watchlist's Range and Default columns.
- The wheel stepping only the focused editor.
- "Write the default" and "Add N defaults to the Batch".
- The Device tree's tooltip H line.

## 2. The look in one paragraph [frontend-design]

**Subject and job.** An engineer reading values and changing set-points. VL-3's job is not a new look; it is the same few marks in the same places in every panel, so a value reads the same wherever the eye lands.

**The marks.** Three, and only three:
- the unit slot;
- the beyond mark (warning ink, the warning glyph in a fixed place, and words);
- the refusal (error border, error words, nothing sent).

The one bold moment stays the refusal before sending. Everything else recedes into `textSecondary` and caption size.

**Rejected defaults**, each of which a generated design would reach for:
- unit pills or badges;
- min/max range bars or sliders (0..4294967295 defeats them, and engineers type);
- spinner arrows inside editors (they take 16 px of a 70 px editor at 280 px, and the wheel and keys do it);
- a per-row ↺ reset icon;
- a coloured range band behind curves;
- a Step column;
- a second value axis.

The house separator " · " and the existing sentence register stay.

## 3. Cross-cutting rules (one look everywhere)

### 3.1 Where the unit goes

**U1. The slot.** A declared unit stands in a slot of its own right of the value:
- `Type.groupSpacing` (8 px) after the digits' right edge;
- left-aligned, in `Type.fixedFamily`;
- `Theme.textSecondary`, or `Theme.selectedForeground` on an active selection.

The slot is as wide as the widest unit shown in that table, grow-only while the table shows, and capped at `5 x Type.bodyPixels`. A longer unit elides at its right and is whole in its tooltip. Digits stand on one right edge; units start at one x.

With no unit in the table the slot is 0 wide. It has no column title: "Value" covers it. [qt-ui-design §1 Proximity, Similarity; dataviz text tokens]

Where today: Details, the Batch pane and the Watchlist. **To add:** the Device tree and the Viewer.

**U2. When it shows.**
- Beside a value only.
- Never beside "–" (no value), a held or struck text, a group's count, a folded struct's summary cell (U4 instead), or a float's hex bits.
- An integer in Hex keeps its unit.
- An open editor keeps the unit right of it, outside the editor, so the editor grows leftwards and the unit stays in sight.

**U3. Never in grammar.** Units never enter text that is pasted back or typed as a path or value:
- Batch item text ("value=0 factor=1");
- Ctrl+C `path = value` lines;
- Copy value;
- parameter sets;
- the Log's "= 2500".

They do enter:
- Copy as table (a "Unit" column after Value);
- the Viewer's TSV (a "unit" column, §9);
- the Plot's CSV and copy header ("measure/Voltage (V)", P1).

[VL-1 §2, kept]

**U4. In folded summaries.**
- A struct member's number carries its unit after it: "{Gain 1.5 V/V, Enabled true, …}".
- An array of numbers carries the unit once after "]": "[1, 1, 1.5, 1] V/V".

Whole parts elide as today; the unit is part of its part. The rule is the same in the Device tree, Details, the Watchlist Tree and the Viewer. [qt-ui-design §2 Understandable: a number without its unit loses its meaning]

**U5. In sentences.** A number in a sentence carries its unit: "Not applied · device holds 1.5 V/V", "Above 50 V", "The device holds 3 Hz.". The forms are A1 "%1 %2" and the range words.

The one exception is a sentence that says what to type: "write 2500 to go back" stays bare unless Q2 is answered yes.

**U6. Spoken.** Wherever a value is spoken (an accessible name or description), it is spoken with its unit through `value_limits::spoken` (A1): "Voltage, Field, 312.4 V, f32, read only". [qt-ui-design §2 Perceivable, Robust]

### 3.2 How the range, the step and the default are told

**H. One sentence.** The H line from `value_limits::hint`, e.g. "Range 100 to 10000 Hz · step 100 · default 1000", is the only form, in five places. Each place carries it as follows.

| Place | Device tree | Details, Batch pane | Watchlist | Viewer | Plot |
| --- | --- | --- | --- | --- | --- |
| Hover tooltip of the value and the name | yes (today) | **add** (closed cell) | value: yes | value: yes | chip: **add** |
| Line 2 under the open editor | n/a | yes (today) | yes (today) | n/a (read only) | n/a |
| Header line (D segments) | n/a | scalar Field (today) | n/a | n/a | n/a |
| Optional column | none | none | Range, Default (today) | none | none |
| Accessible description | yes | **add** | **add** | **add** | **add** |
| Value properties (Alt+Enter, §3.7) | **add** | **add** | **add** | **add** | n/a |

[qt-ui-design §1.3: hover is an enhancement, not the disclosure; §1 Recognition over recall]

**Why no more columns.**
- The Device tree is navigation, not a table of measurements: a Range column there adds choices without adding a task [qt-ui-design Hick's law].
- Details' table is Name, Value and Type at 280-600 px: no room [qt-ui-design §1 Responsiveness].
- The step is an input convenience, relevant only while typing, so it lives in the H line and has no column.

**The default's two forms.**
- In menus, as words: "Reset to default (1000 Hz)".
- In the H line, bare after a range that already names the unit: "default 1000".
- An enum's default is also marked in its choice list: "Run (1)    default", the mark in `textSecondary` (R7).

### 3.3 A value past its range, never by colour alone

**O. Three cues, one place each.** [qt-ui-design §1.4, §2; dataviz status colours ship with icon + label]
1. **Ink.** The value in `Theme.warning`. On an active selection the ink turns `Theme.selectedForeground`, since warning is 3.62:1 on `stateSelected`; the words remain.
2. **The glyph.** The warning `ErrorGlyph` in a **fixed place**, never glued to the digits: it must not move when the reading changes (the owner's complaint of 12 December about the Watchlist's marks). The place depends on the surface:
   - **A Status column (Watchlist).** The Status cell says "Above range", "Below range" or "Outside range" in warning ink; as a glyph it is "!" in warning. Nothing extra in the value cell.
   - **Line 2 (Details, Batch pane).** The glyph starts line 2, then the O words (today).
   - **Neither (Device tree, Viewer, Plot chip).** The glyph stands in a **mark slot at the Value column's left edge**, the slot the Watchlist already uses for its pushed and read-back marks (`markSlot`). The digits keep their right edge.
3. **Words.**
   - O4-O9 ("Above the device's range, 0 to 300 V") in the tooltip, the accessible description and the value properties.
   - The Watchlist Status adds O10 "Shown as the device sent it.".

**Nothing is clamped, rounded or hidden.** The number shows as read, in every form, and the Plot draws it where it is.

**Two kinds of "beyond", two inks.**
- *Warning* means the device reported it: a fact about a reading.
- *Error* means a value of the user's would be refused if sent: a typed text, a Batch item, a saved value.

A Batch item holding an out-of-range value is therefore an error (§7), not a warning.

### 3.4 Reset and Write the default

| Where | Item | What it does | Undo |
| --- | --- | --- | --- |
| Details, one value | R1 "Reset to default (1000 Hz)" | puts the default into the draft or the request; nothing is sent | Cancel drops the draft, as any draft edit |
| Details, a branch or the root row | R2 "Reset %Ln values to their defaults" (**add**) | every value under it that declares a default; the others keep theirs | as above |
| Batch pane | R1, R2 | sets the item's values | one UR-1 step, "Reset rateHz to default" (R5) or R2; a branch is one step |
| Watchlist, one row | R3 "Write the default (1000 Hz)" (today) | writes at once | UR-1's irreversible note, naming the old value |
| Watchlist, a selection or a branch | R4 "Add %Ln defaults to the Batch" (today) | one Batch step | the Batch step |
| Device tree, Viewer, Plot | none | the tree navigates, the Viewer is read-only, the Plot draws | n/a |

- **Shown only where a default is declared.** Disabled, still shown, while:
  - changes are off;
  - the row is not writable;
  - the value already equals the default (for R2: when every value under it does).
- **No new shortcut.** Every menu opens with Shift+F10 or the Menu key; the line 2 hint shows the default to type. [qt-ui-design §1.3; Hick's law]
- **No confirmation dialog.** A draft and the Batch are the review step; R3 names the value it writes. [qt-ui-design §1 Error prevention; Performance Load]

### 3.5 How the keyboard and the wheel step

The keys and the wheel act in an **open text editor only**: Details, the Batch pane, the Watchlist, and the Watchlist's Limits form (§6.6).

| Input | With a declared step | Without one |
| --- | --- | --- |
| Up / Down | one step up / down (today) | **taken and ignored** (new): the table never moves under an open editor |
| Page Up / Page Down | **ten steps** (new; QAbstractSpinBox's convention) | taken and ignored |
| Wheel over the focused editor | one step per 120 units of angle (today) | the table scrolls (today) |
| Wheel over an unfocused cell | the table scrolls (today); a hovered value never changes | the same |
| Escape | puts back the value the editor opened with (today) | the same |

Rules:
- **S1. Clamped, never refused.** A step is held to the range: a result past a bound stops at it, so stepping never produces a refusal.
- **S2. A step never moves against its key.** Up never lowers the text; Down never raises it. When the clamped result would (stepping from outside the range), the key does nothing and is still taken. This changes `stepped` (Warning 5).
- **S3. No step is invented.** Without a declared step the keys do nothing, even for an integer; see Q5 for the owner. [VL-1 "never invent"]
- **S4. The step is told.**
  - Line 2 shows "step 100" (today).
  - The open editor's accessible description adds "Up and Down change it by 100." (new string K1).
  - The H line in the tooltip says "step 100".
- **S5. Nothing is sent by a step.** The text is kept as typed text: Enter, Tab or a click away keeps it; Escape drops it (today). [qt-ui-design §1.3; §1 Error prevention]

### 3.6 How an editor refuses before sending

**Every path that sends a value checks it against the device's range first, with the E words.** Today only the typed editors do. [qt-ui-design §1 Error prevention; owner: "the client checks before sending"]

| Path | Today | Proposed |
| --- | --- | --- |
| Details and Batch pane cell, typed | refused: error border, line 2 E words, announce (today) | unchanged |
| Watchlist cell, typed | refused, then held "Not written: …" (today) | unchanged |
| Batch "+" row `name=value` | **type only** | refused in the "+" row's notice in error ink with its glyph: B1 "factor takes 0 to 10 V/V, not 20." / B2 without a unit; nothing added |
| Batch Execute with an item past its range | **sent** | refused before anything is sent (§7), the item made current |
| Watchlist "Write the saved value (20000)" | **sent** | refused: the notice says W1 "Not written: rateHz = 20000. Enter a whole number from 100 to 10000 Hz."; announced; nothing sent |
| Watchlist "Add %Ln saved values to the Batch" | **added** | all or nothing: W2 "Not added: %Ln saved values are outside their device's range: %1." (%1 lists up to 3, "rateHz 20000, gain 12, …") |
| Write the default / Add defaults | in range by the SDK's build rule | unchanged (no check needed) |
| Device refuses a value the client let through | device's own words (today) | unchanged |

No override to send an out-of-range value from the GUI (VL-1 Q4; setter tests belong in SDK scripts).

### 3.7 Value properties (Alt+Enter)

The keyboard way to see a value's declarations without hovering. It uses the app's existing Alt+Enter = Properties convention from the Files panel (`DeviceFileProperties.qml`). [qt-ui-design §1.3; Jakob's law]

**Where.** Alt+Enter on a value row, or "Properties" in its row menu, in the Device tree, Details, the Batch pane, the Watchlist and the Viewer.

**What opens.** A non-modal popover beside the row, the same `Popup` look as the file properties: `Theme.surface`, hairline `Theme.outline` and the soft shadow. Its rows:
- Path (with Copy);
- Type and access;
- Unit;
- Range;
- Step;
- Default;
- and, for a value past its range, the O words in warning ink after the warning glyph.

Rows the device does not declare are left out.

**Behaviour.**
- Esc closes it, and the keyboard returns to the row.
- It is not a form: it holds no actions, which stay in the row menus.

Shared component `ValueProperties.qml`; object name `valueProperties`.

```
Alt+Enter on Gain (Details, 420 px)
| ▾ {} Config                                 Config |
|    ∘ Gain                          1  V/V   f32    |
|      +-------------------------------------+       |
|      | device/Config.Gain           Copy   |       |
|      | Type     f32 · read and write       |       |
|      | Unit     V/V                        |       |
|      | Range    0 to 10                    |       |
|      | Step     0.5                        |       |
|      | Default  1                          |       |
|      +-------------------------------------+       |
```

## 4. Device tree

**Current**
- The unit is glued to the preview value, "230 V", right-aligned, so "0" (Counter) ends where the "V" ends (`EndpointTreeRow.qml:224-225`; screenshots `details-ui/tree-table-320.png`, `tree-table-900.png`).
- The beyond glyph is placed from `contentWidth`, left of the digits (`:511-518`), so it moves with every reading.
- The tooltip and description carry the H line, or H6 "Unit V" (`DynamicModels.cpp:1361-1387`). Good.
- The folded struct summary has no units ("{Gain 1, Enabled true, Sample…").
- No value properties.

**Inconvenient**
- Digits are not on one edge, so a column of readings cannot be scanned [qt-ui-design §1 Similarity].
- The moving glyph [frontend-design: motion only to draw attention; the owner's complaint].
- Summaries without units [U4].

**Proposal**
- U1 unit slot in the Value column: the slot sits at the column's right, the digits right-aligned before it. Width is the widest unit seen, as the Watchlist's `unitSeen`. `valueColumn` counts the slot. New object name `endpointRowUnit`.
- The O glyph moves to the mark slot at the Value column's left edge (fixed x). The slot is 0 wide until a shown row is past its range, then stays for the session of the tree, so it never toggles with readings. Object name stays `endpointRowBeyond`.
- U4 summaries with units.
- §3.7 Alt+Enter.
- No column for range or default (§3.2).

```
280 px, values on                       420 px
| Name             Value    Type |      | Name                      Value       Type   rw |
| ▾ ☐ measure          4 Fields |      | ▾ ☐ measure                         4 Fields    |
|   ☐ Voltage  (!) 312.4 V  f32 |      |   ☐ ∘ Voltage        (!)  312.4 V    f32    r-  |
|   ☐ Current        2.01 A f32 |      |   ☐ ∘ Current              2.01 A    f32    r-  |
|   ☐ Counter         130   u64 |      |   ☐ ∘ Counter               130      u64    r-  |
| ▾ ☐ device            1 Field |      | ▾ ☐ device                          1 Field     |
|   ☐ Config {Gain 1 V/V,…}  …  |      |   ☐ {} Config  {Gain 1 V/V, Enabled true, …} rw |

1,200 px: the same columns, the Value column wider; the unit slot and the mark slot keep their x.
(!) = the warning ErrorGlyph in the fixed mark slot; digits keep one right edge, units one left x.
```

**Priority**
- Unit slot: **must**.
- Fixed glyph: **should**.
- Summaries: **should**.
- Properties: **should**.

**Acceptance checks** (`tests/qml_layout/DeviceTreeKinds` or a new `DeviceTreeLimits`)
1. With previews on and rows "312.4"/V, "2.01"/A, "130"/no unit: every `endpointRowValue`'s right edge in the tree's coordinates is equal (±0.5 px). Every visible `endpointRowUnit` has the same x. `endpointRowUnit` is invisible on Counter.
2. Change Voltage's preview from 312.4 to 3999.5 (both past a 0..300 range): `endpointRowBeyond` x is unchanged; its colour is `Theme.warning`; `selectedForeground` when the row is current and active.
3. The tooltip text (`endpointRowValueToolTip.text`) contains "Range 0 to 300 V" and "Above the device's range, 0 to 300 V".
4. The accessible description contains "312.4 V".
5. A folded Config shows "{Gain 1 V/V," in `endpointRowValue.text`.
6. Alt+Enter on Gain opens `valueProperties` whose text contains "Range" / "0 to 10" / "Step" / "0.5". Esc closes it and the tree keeps active focus on the same row.

## 5. Details (a Field, a request, a response)

**Current**
- The unit slot, line 2 H while editing, E refusal, header D segments, R1 and line-2 beyond words with the glyph are all built (`value-limits-details.png`; `ValueCell.qml`; `EndpointPanel.qml:794-826`, `:157-175`).
- A closed cell shows no limits anywhere (Critical 5).
- The unit shows beside "–" and beside a held text (Warning 3).
- Up and Down without a step are handed to the TableView (Warning 4; the outcome is **not established**).
- Steps can move against the key (Warning 5).
- No R2 branch reset.
- No R7 default mark.
- The header line puts "4 bytes" before the range.
- The refused-Apply note says "device holds 1.5" with no unit (`details-refused-560.png`).
- A Service response shows no units (Opportunity 1).
- Accessible text without units.

**Inconvenient**
- With changes off (the default), an engineer must allow changes and open an editor just to learn a range [qt-ui-design §1.3, Performance Load].
- A screen reader never hears the unit [§2].
- A table might jump under an open editor [§1.3 no traps; error prevention].

**Proposal**
1. **Closed cell tooltip and description.** The value's hover tooltip (new object name `valueToolTip`) shows:
   - the value with its unit when cut;
   - the stale note;
   - the O words when beyond;
   - the H line.

   The name's tooltip adds the H line after the detail. The row's `Accessible.description` adds the H line, and the value spoken with A1. **must**
2. **U2 in ValueCell.** `unitLabel.visible` also requires `!noValue && !held && !isAggregate`; it stays visible while open and while pending. **should**
3. **§3.5 keys.**
   - The open TextField takes Up, Down, Page Up and Page Down always.
   - Page Up and Page Down step 10x.
   - S2 in `stepped`.
   - K1 is added to the editor's description.

   **must** for "taken" (it removes a possible jump), **should** for x10 and S2.
4. **R2 on branches and the root row:** "Reset %Ln values to their defaults", with object name `detailsResetDefaults` beside `detailsResetDefault`. Counts the scalar values under the row that declare a default and differ from it. Disabled when the count is 0; hidden when none declares one. **should**
5. **R7.**
   - In an enum's or bool's list, the default's entry carries "default" at its right in `textSecondary`.
   - Its accessible name is "%1, default" (R7).
   - The closed choice cell shows nothing extra.

   **should**
6. **Header order** for a scalar Field: "Field · u32 · read and write · range 100 to 10000 Hz · step 100 · default 1000 · 4 bytes · ID 1:0 (0x00010000)". The byte size moves after the limits, so it and the ID elide first. The whole line stays in line 2's tooltip. **should**
7. **U5 in notes.** "Not applied · device holds 1.5 V/V" (the model's note role uses A1). **could**
8. **Responses.** Units, ranges and the beyond mark on response rows once the SDK can answer a response member's limits (Q7). Until then nothing, honestly. **should, blocked** - built 13 December 2026 (telemetry-sdk #115, telemetry-ux #208): the rows read by the reply's type; its default and step are not shown, for a reply is never written. The emulated device's control/Scale answers in V, 0 to 300.
9. **§3.7 Alt+Enter.** **should**

```
280 px, changes off, Gain hovered          420 px, Gain open, step 0.5, typing 1.5
| device/Config           [Read] |         | device / Config                  [Cancel][Apply] |
| Field · struct Config · 9 b…   |         | Field · struct Config · read and write · ID 1:0  |
| Name         Value       Type  |         | Name                     Value           Type    |
| ▾ Config               Config  |         | ▾ {} Config                              Config  |
|   Gain         1 V/V    f32    |         |    ∘ Gain              [   1.5 ] V/V    f32     |
|   +---------------------------+|         |      Range 0 to 10 V/V · step 0.5 · default 1   |
|   |Range 0 to 10 V/V · step   ||         |    ∘ Enabled              true          bool    |
|   |0.5 · default 1            ||         |    ∘ SamplePeriodMs        100 ms       u32     |
|   +---------------------------+|
|   Enabled      true     bool   |         Up: "2"; Page Up: "6.5"; Up at 10: nothing, key taken;
|   Sample…dMs   100 ms   u32    |         Esc: "1" back, nothing sent.

1,200 px: as 420 px; line 2 right-aligned on the value's edge when it fits (today's rule).
```

**Acceptance checks** (`tests/qml_layout/ValueCell.cpp`, `DetailsTree*`, `ValueLimits.cpp`)
1. A closed `valueCell` with `limitsHint` "Range 0 to 10 V/V · default 1": hovering `valueText` shows `valueToolTip` whose text contains that hint. The row's `Accessible.description` contains it and "1 V/V".
2. `valueUnit` is invisible when `value` is "–", and when `heldText` is non-empty and not pending. It is visible when open, with x unchanged from closed (±0.5 px).
3. In Details (`valueTree`), open a cell with no step, press Up: `scalarEditor` keeps `activeFocus`, its text is unchanged, and `valueTree.currentRow` is unchanged. The same for Page Down.
4. With step 0.5 and range 0..10:
   - Page Up from "1" gives "6";
   - Page Up from "6" gives "10";
   - Up at "10" leaves "10" and the event is accepted;
   - nothing reaches `setText` until Enter.
5. `ValueLimits.cpp`:
   - `stepped(rate, "50", U32, -1) == ""`;
   - `stepped(rate, "10500", U32, +1) == ""`;
   - `stepped(rate, "50", U32, +1) == "150"` (unchanged);
   - `stepped(rate, "10500", U32, -1) == "10000"` (unchanged; moves the right way).
6. Root-row menu: `detailsResetDefaults.text` is "Reset 2 values to their defaults" for a Config with two defaults differing. Triggered, the status line says "Edited, not applied" and both cells hold their defaults. Disabled when they already equal.
7. An enum cell with default Run: its open list's entry for Run has a child text "default"; its accessible name ends ", default".
8. Header line 2 of `bench/Stepped.rateHz` reads with "range 100 to 10000 Hz · step 100 · default 1000" before "4 bytes".

## 6. Watchlist (List and Tree)

**Current**
- The unit slot, Range and Default columns, line 2 H and E, Status O1-O3 + O10, R3, R4 and VL-2 stepping are built (`value-limits-watchlist.png`; `WatchlistPanel.qml:2729-2746`, `:3297-3339`, `:3422-3425`; TypedWatch check).
- Status for a device-range crossing is muted, and its narrow glyph is "·" (Critical 2).
- Saved-value writes skip the range (Critical 1).
- The unit is not spoken (`:2901-2912`).
- Limits form: no unit, no device range (`:3777-3860`); "Above 50" has no unit.
- Folded Tree summaries without units.
- The Range column and the refusal are decimal in the Hex form (E3/E4 not built).

**Inconvenient**
- The single most important state, a reading the device itself says is impossible, is drawn quieter than "No update for 3 s" [qt-ui-design §1.4; §2 never colour alone].
- The user's Limits form asks for numbers with no unit and no hint of what the device allows [Recognition over recall].

**Proposal**
1. **O in Status.**
   - `statusLabel.color` warns when `problem || beyond !== 0 || rangeBeyond !== 0 || setDiffers`.
   - The glyph text is "!" and warning when `problem || beyond !== 0 || rangeBeyond !== 0`.
   - On an active selection, `selectedForeground`.

   **must**
2. **U6.** The row's accessible name speaks `shownText` with its unit (A1). The description adds the H line and, when beyond, the O words. **must**
3. **§3.6 saved values:** W1 and W2 through a provider check, `watchRangeRefusal(row, text)` over `limitsRefusal`, before `writeWatch` or `addBatchPaths`. **must**
4. **The Limits form.** Below the title:
   - L1 "The device declares 0 to 300 V." (L2 without a unit), object name `watchLimitsDeviceRange`; it is shown only when the value declares a range.
   - The unit after each field, `watchLimitUnitLow` and `watchLimitUnitHigh`, in `textSecondary`.
   - Up and Down step the fields by the device's step (§3.5).
   - The fields stay empty unless the user set them: nothing is invented, and the device's range is not the user's alarm.

   **should**
5. **U5 in the user's Limit words:** "Above 50 V", "Below 0 V" in Status, its tooltip and Copy as table. **should**
6. **U4 in Tree summaries.** **should**
7. **Hex form.** E3/E4 refusal with hex bounds ("Enter a whole number from 100 to 10000 Hz (0x0064 to 0x2710)."); the Range column shows "0x0064 to 0x2710" for integers in Hex. **could**
8. **§3.7 Alt+Enter.** **should**
9. **Add-a-path completion**: a candidate's unit after its type ("f32 · V"). **could**

```
280 px (Status as a glyph)                 420 px                                          1,200 px, Columns: Range, Default
| Name            Value    rw ! |          | Name               Value      Type  rw  Status |   | Name                   Value     Min    Max   Range         Default  Type rw Status
| Voltage      312.4 V   r- ! |          | measure/Voltage   312.4 V    f32   r-  Above range |   | measure/Voltage      312.4 V   229.8  312.4  0 to 300               f32  r- Above range
| Current       2.01 A   r-   |          | measure/Current    2.01 A    f32   r-              |   | device/Config.rateHz  2500 Hz   2500   2500  100 to 10000  1000     u32  rw
| rateHz        2500 Hz  rw   |          | Config.rateHz      2500 Hz   u32   rw              |   | device/Mode         Run (1)                                Run (1)  Mode rw
"!" in Theme.warning (was "·")             "Above range" in Theme.warning (was muted)

Limits form (any width, max 360 px)
+---------------------------------------------+
| Limits of measure/Voltage                   |
| The device declares 0 to 300 V.             |
| Low [          ] V    High [          ] V   |
| Clear                       Cancel   Apply  |
+---------------------------------------------+
```

**Acceptance checks** (`WatchLook.cpp`, `TypedWatch.cpp`, `ValueLimits.cpp`)
1. A row with `rangeBeyond` 1 and no user Limit:
   - `watchRowStatus.text` is "Above range" and its colour is `Theme.warning`.
   - Narrowed until `statusGlyph`: the `watchRowStatusGlyph` child text is "!" and its colour is `Theme.warning`.
   - Current and active: `selectedForeground`.
2. A row "312.4"/V: the delegate's `Accessible.name` contains "312.4 V"; `Accessible.description` contains "Range 0 to 300 V".
3. A saved value 20000 for range 100..10000: triggering `watchRowWriteSaved` makes no write call (the provider spy count is unchanged). The notice text is W1 and is announced.
4. A selection with one out-of-range saved value: "Add 2 saved values to the Batch" adds nothing (the Batch count is unchanged) and says W2.
5. `watchLimitsForm` on a value with range 0..300 V: `watchLimitsDeviceRange.text` is "The device declares 0 to 300 V."; `watchLimitUnitLow.text` is "V"; `watchLimitLow` is empty. Up in `watchLimitLow` with "250" and step 10 gives "260".
6. A user Limit high 50 on "V": `watchRowStatus.text` is "Above 50 V".

## 7. Batch

**Current**
- The item pane is Details' panel with limits: unit slot, H, E, R1 and beyond (`DynamicBatch.cpp:999-1006`).
- List rows show the item's values in grammar ("control/Scale value=0 …", `batch-760.png`). Right per U3.
- The "+" row and Execute do not check the range (Critical 1).
- An out-of-range item, possible from a saved project or a descriptor whose range narrowed, has no mark in the list.
- No R2 in the pane.

**Inconvenient.** The Batch is where several writes are reviewed before Execute, and it is the one place a value past the range can reach the device unchallenged [qt-ui-design §1 Error prevention].

**Proposal**
1. **The "+" row** refuses B1/B2 in its notice line: error ink with the error glyph, the existing `noticeRefused` look. Nothing is added; the typed text stays for correction. **must**
2. **Execute refuses before sending** when any item holds a value outside its device's range (all or nothing; Q4):
   - the notice says X1 "Not executed: item %1, %2 = %3. %4" (%4 the E words);
   - the first such item becomes current, so its pane shows the cell;
   - it is announced;
   - nothing is sent and no Log line is written.

   **must**
3. **The row mark.** An item with an out-of-range value shows the error `ErrorGlyph` (`batchRowBeyond`) in the Item cell before its values text, the values in `Theme.error`. The row's tooltip and description say E5-style "factor = 20: Enter a number from 0 to 10 V/V.". In the pane, the cell shows line 2 "Not sent: Enter a number from 0 to 10 V/V." in error ink (new string N1), like the Watchlist's "Not written: …". **should**
4. **R2 in the pane:** "Reset %Ln values to their defaults", one UR-1 step. **should** (it comes with §5's R2)

```
420 px, item 1 holds factor=20 (range 0..10 V/V)
| Batch 3 items  Clear                         [Execute Batch] |
| #  Operation  Item                            Outcome        |
| 1  ⇄ Call     control/Scale (x) value=0 factor=20     –      |
| 2  → Execute  control/Reset                           –      |
| 3  ∘ Read     device/Config                           –      |
| (x) Not executed: item 1, factor = 20. Enter a number from   |
|     0 to 10 V/V.                                             |
(x) = the error ErrorGlyph; "value=0 factor=20" in Theme.error

280 px: the path drops segments before the values hide (PL-1's rule); the glyph stays with the values,
or with the leaf when the values hide; the tooltip carries the words.
1,200 px: as 420 px, the pane beside the list.
```

**Acceptance checks** (`BatchAdd.cpp`, a new Batch-limits block)
1. Typing "control/Scale factor=20" and Enter in the "+" row: the item count is unchanged, the notice text is "factor takes 0 to 10 V/V, not 20.", and `noticeRefused` is true.
2. An item injected with factor=20 (the provider's API, as a loaded project would): `batchRowBeyond` is visible, `batchRowValues` colour is `Theme.error`, and the row tooltip contains "Enter a number from 0 to 10 V/V.".
3. Execute Batch with that item: the provider's execute spy count is 0, the notice starts "Not executed: item 1, factor = 20.", the current item is 1, and the Log row count is unchanged.

## 8. Viewer (device files, `values.bin`)

**Current**
- The unit is glued to the value (`ValuesRow.qml:124`).
- A value past its range has warning ink and words only in a hover tooltip, with no glyph (`:123-129`; Critical 3).
- The accessible name speaks the bare value without the O words (`:79-84`).
- The H line is in the value tooltip (good).
- TSV is "path value type" with no unit (`ValuesContent.cpp:1324`, `:1346`).
- Folded summaries have no units.
- Read-only: no Reset (right).

**Proposal**
1. U1 slot (`valuesRowUnit`). **must**
2. O glyph in the mark slot at the Value column's left edge (`valuesRowBeyond`). **must**
3. U6 and O words in `Accessible.name` and description: "Voltage, Field, 312.4 V, above the device's range, 0 to 300 V, f32". **must**
4. The changed mark (2 px info line at the row's left) and warning ink can coincide: warning wins the ink, the info line stays. **unchanged**
5. TSV gains a "unit" column after "value" when any row has one. **could**
6. U4 summaries. **should**
7. §3.7 Alt+Enter. **should**

```
420 px                                                   280 px (Type gives way first, as today)
| ▾ measure                            4 Fields      |   | ▾ measure              4 Fields |
|   ∘ Voltage      (!)    312.4 V      f32    r-     |   |   ∘ Voltage  (!) 312.4 V        |
|   ∘ Current               2.01 A     f32    r-     |   |   ∘ Current       2.01 A        |
|   ∘ Counter               130        u64    r-     |   |   ∘ Counter       130           |
1,200 px: wider Value column; the unit slot and the mark slot keep their x.
```

**Acceptance checks** (a new `ValuesLimits` block)
1. All `valuesRowValue` right edges are equal (±0.5 px), and all visible `valuesRowUnit` x are equal.
2. A row past its range: `valuesRowBeyond` is visible with colour `Theme.warning`; its x is unchanged when the value text changes from "312.4" to "3999.5".
3. `Accessible.name` contains "312.4 V" and "above the device's range".
4. Copy as TSV header: "path\tvalue\tunit\ttype" when a unit is declared, "path\tvalue\ttype" when none.

## 9. Plot and Trend [dataviz]

**Current**
- Chips: "230.1 V" and "Δ +0.12 V" in one textPrimary label (`TracePlot.qml:1259-1273`, `plotChipValue` at `:1372-1380`).
- Measure: "Newest" and Δ carry the unit inline, Min to Std dev do not (`:1014-1024`). The Measure row's accessible name has none (`:1177-1181`).
- Shared axis: no title.
- Stacked lane names: no unit (`TraceView.cpp:2677-2695`; `trace-plot-stacked-760.png`).
- CSV and copy header: the path only (`TraceView.cpp:1016-1040`).
- A beyond reading is not marked on its chip.
- Trend: no units (CL-3 not built; built 13 December 2026).

**Proposal**
1. **One unit per axis, lane or row** [dataviz: label selectively; text tokens].
   - **Shared axis title P0:** the unit as a caption in `textSecondary`, above the top value label, left-aligned over the value-label column. It is drawn only when every plotted number has the same unit and none has a multiplier or offset.
   - **Otherwise no title.** The value labels' tooltip says P2 "Values in %1" (one unit, untransformed) or P3 "The numbers are in different units: %1. Stack them (L) to give each its own scale.".
   - **The first time a second unit joins an unstacked Plot,** the notice says P3 once ("done" kind, 5 s). It never stacks by itself: the layout is the user's.
   - **One axis, never a second scale** [dataviz anti-pattern 1]. Mixed units are answered by Stack, which is small multiples.
   - `TraceView` exposes `axisTitle` (string) for checks.

   **should**
2. **Lane names P1** "Voltage (V)" in the lane chip; the unit is dropped while that curve has a multiplier or offset (the chip already says "x100 +0.5"). Bool and enum lanes: no unit. `lanes()` entries gain "name". **should**
3. **Measure.**
   - A "Unit" column right of the Name column, only when any plotted number has a unit; its width follows U1 (widest, cap 5 body widths).
   - Every figure, Newest and Δ included, is a bare number, so the column of digits aligns [dataviz: tabular figures in columns].
   - The Unit column never gives way: the figures drop 7, 5, 3 as today, with its width taken from the room first.
   - The row's accessible name speaks the unit once: "Voltage, in V: minimum …".

   **should**
4. **CSV and copy header P1:** "measure/Voltage (V)". **should**
5. **Chips.**
   - The unit in `textSecondary` after the number (dataviz text tokens, two inks in one chip). **could**
   - A reading past its device's range: the value in warning ink with the warning glyph at the left of the chip's fixed value slot, and the O words in the chip's tooltip and accessible description. **should**
6. **Range guides on the graph** (Q3): built 13 December 2026 with S4-H's Limits ([UX #207](https://github.com/shpegun60/telemetry-ux/pull/207)). They correct VL-1's deferred sketch to dataviz's reference-line spec:
   - 1.5 px dashed (6 on, 4 off) in `textSecondary`, never the curve's colour;
   - over bars and under data lines;
   - ending in name and number at the right edge ("max 300 V");
   - drawn only where unambiguous: in a stacked lane (one curve) or for the focused curve on the shared axis;
   - ignored by Auto.

   VL-1's "two 1 px dashed lines in the curve's colour" breaks dataviz's "never a series colour" rule.

   As built, where this left a choice open:
   - the only number on the shared axis has its lines too: they can be nobody else's;
   - the device's bounds are "max" and "min", the user's "high limit" and "low limit"; the user's lines have shorter dashes (2 on, 3 off), so whose a line is shows before its words are read;
   - two bounds on one number are one line with both names, and words never lie over words;
   - ignored by Auto, they would often never be seen: "Fit values to limits" (Shift+A) takes them in, with room for the words;
   - "Show limit lines" turns them off for a Plot, with Undo, kept by the project (the owner, 13 December 2026).
7. **Trend.** Units only as the recording kept them (CL-3); an older run shows none and never borrows a live descriptor's. The chip tooltip of a run without units says T2 "This recording keeps no units." **could, after CL-3** - CL-3 built 13 December 2026: the chips, Measure, the axis, the copies and the CSV have the unit, a recorded value past its range is marked, and the device's range lines are drawn with the Plot's own menu. With every run on one axis a value shows what its runs agree on. T2 was left out: a recording from before and a device that declares nothing cannot be told apart.

No new hue, so there is no palette to validate. Warning is a status colour and always comes with the glyph and words [dataviz: status colours reserved].

```
420 px, one unit, unstacked                         420 px, stacked, mixed units
| Follow  1 min  10 min  All        Measure |       | ...                                       |
| ─ measure.Voltage  230.1 V ×  ─ Vref 229.8 V ×|   | 300┤ ─ Voltage (V)                         |
| V                                         |       | 200┤──────╱╲────────                       |
| 240┤          ╱╲                          |       |  2.1┤ ─ Current (A)                        |
| 230┤─────────╱  ╲──────────               |       |  2.0┤──╲__╱‾‾╲____                         |
| 220┤                                      |       | Ready ▬▬▬    ▬▬▬▬▬                         |
|     12:04:10     12:04:30     12:04:50    |       |   12:04:10        12:04:40                 |

Measure, 1,200 px (7 figures)
| Name              Unit   Newest      Δ     Min     Max    Mean   Pk-pk  Std dev |
| measure.Voltage   V       230.1  +0.12   229.8   312.4   231.4    82.6     4.9  |
| measure.Current   A        2.01  -0.02    1.98    2.05    2.01    0.07    0.01  |
| device.Ready             true                     53.4 % of the time · 3 changes|
Measure, 280-320 px (3 figures): Name, Unit, Newest, Min, Max.
```

**Acceptance checks** (`TracePlot.cpp`, `Trend.cpp`)
1. Two numbers in "V", unstacked: `view.axisTitle` is "V". Add one in "A": `axisTitle` is "", the notice is P3 once (adding a fourth curve does not repeat it), and the value-label tooltip is P3.
2. One curve with multiplier 2: `axisTitle` is "".
3. Stacked: the `lanes()` names are "Voltage (V)" and "Current (A)"; with a multiplier on Voltage, "Voltage".
4. Measure: a column header "Unit" exists only when a unit is declared; the `plotMeasure` row cell texts for now and Δ contain no unit; the Unit cell is "V".
5. `valuesText(true)` first line contains "measure/Voltage (V)".
6. A chip of a reading past 0..300: `plotChipValue` colour is `Theme.warning`, a chip glyph `plotChipBeyond` is visible, and the chip description contains "Above the device's range, 0 to 300 V".

## 10. Problems

**Current.** Problems holds connection, device limitation and identity (`SessionProblems.cpp:43-62`), plus the client's workspace, project, watch-config, transfers and history problems (`Main.qml:623-836`, `ProjectProblems.qml`). Nothing about values.

**Assessment.** A reading outside the device's own declared range is "wrong now" by Problems' charter: the device contradicts its descriptor. Today it is visible only while the Watchlist row is on screen [qt-ui-design §4.5's spirit: persistent state, though this is desktop].

**Proposal (Q1; could).**
- One grouped warning, key `watch.range`, source "Watch": V1 "%Ln watched values are outside their device's range" with the path list (LG-1's "20 paths then and N more").
- It resolves when none is beyond for 2 s, so a value hovering at a bound does not toggle the status bar's count.
- Go to selects the first such row in the Watchlist.
- The user's own Limits stay in the Watchlist: they are a view setting, not the device's contract.

**Acceptance checks**
1. With one watched row past its range: `problemsModel.has("watch.range")`, severity 1, text V1, list = [path].
2. Back in range for 2 s: resolved.
3. Back in range for 1 s and out again: still one problem, its since unchanged.
4. The device gone: the problem goes with it, and no line says that it was resolved.

## 11. Log

**Current.** A write logs "path = value · written", the value as typed with no unit (`DynamicConfiguratorProvider.cpp:5251-5254`). Client-side refusals log nothing.

**Proposal.** No change, and checks that keep it so:
- **Units stay out of the Log's values** (U3). The line records what was sent, in the grammar the Batch "+" row takes ("value=0 factor=1"); several arguments with a unit each would be noise.
- **A refusal before sending writes no Log line**: nothing happened on the wire. The panel's notice and announcement say it.

[Ockham; frontend-design: words do one job]

**Priority.** **must** (as guards only).

**Acceptance checks**
1. A Watchlist write of 2500 to a Hz value: the newest Log line contains "= 2500" and not "Hz".
2. A refused Enter, a refused "+" row, a refused Execute and a refused saved-value write: the Log row count is unchanged after each.

## 12. Open questions for the owner, each with my recommendation

1. **Problems for readings outside the device's range** (§10). Recommended: yes, one grouped Watch warning with a 2 s hold, for the device's range only.
2. **Accept a typed unit after the number.** For example "2500 Hz" in an editor or the "+" row, so a value copied from a chip or a sentence types back.
   - Recommended: yes, the exact declared unit only, optionally after one space, case-sensitive ("mV" is not "MV").
   - Never a prefix: "2.5 kHz" stays refused with the E words, which name the unit.
   - Then U5 can carry units in "write 2500 Hz to go back" too.
   - If no: every sentence that tells the user what to type stays bare.
3. **Range guides on the Plot** (VL-1 Q6, refined in §9.6). Recommended: later, together with S4-H's Limits, in dataviz's neutral reference-line form, only for a lane's one curve or the focused curve.
4. **A Batch item outside its range at Execute.** Recommended: refuse the whole run before anything is sent and make the item current. Skipping the item would change the order's meaning; a Batch is a sequence.
5. **Stepping without a declared step.** Recommended: none, not even 1 for integers: the keys mean "the device's step" everywhere, and a float has no natural step. Page Up and Page Down as ten steps, the spin-box convention, is the designer's call and is in §3.5.
6. **Alt+Enter for value properties** (§3.7). Recommended: yes. It is the app's existing Properties key (the Files panel), and it gives keyboard users the declarations without a pointer.
7. **Units and ranges on Service responses.** This needs the SDK to answer a response member's limits: no path names a response today (`DynamicConfiguratorProvider.cpp:1282-1286`). Recommended: yes, an SDK lookup by type and member path, built before the client shows them; until then responses show none. Whether the descriptor already carries them for a reply struct is not established. *Established 13 December 2026: it does, with the reply's struct, so only the lookup was missing (telemetry-sdk #115).*
8. **Confirm VL-1's recommendations that were built without your explicit answer:**
   - Q1: no UR-1 undo of a Watchlist write;
   - Q4: no override to send out of range;
   - Q5: "Write the default" in the Watchlist, "Reset to default" in drafts;
   - Q7: the device's unit and range win over a presentation file's;
   - Q8: old recordings show no units;
   - Q9: no "Unit" column title.

   Recommended: confirm all six; VL-3 builds on them.

**Where something looks wrong, plainly:**
- **The ROADMAP row VL-3 says the Viewer and the Batch's request editors have "none of it."** They have most of it. The gaps are elsewhere: the Batch's "+" row, Execute, and the Watchlist's saved-value writes send out-of-range values. That breaks the rule you set, "the client checks before sending."
- **VL-2's clamping moves a value against its key** from outside the range (Warning 5). That is an implementation slip, not your decision; S2 fixes it.
- **VL-1's deferred Plot range-guide design uses the curve's colour** for dashed lines. Dataviz reserves curve colour for data and draws reference lines in a neutral ink with their name and number; §9.6 corrects it.

## 13. Build order (each slice one PR; UX first, the client's pin and evidence after each train)

| Slice | Repository | What | Checks |
| --- | --- | --- | --- |
| VL-3a One look, fixes | UX | Watchlist Status ink and glyph for the device's range (§6.1); U6 spoken units in the Watchlist, Details, Viewer and Measure (A1); ValueCell U2 (no unit beside "–" or held); Details' closed-cell tooltip and description with H (§5.1); Viewer glyph and accessible words (§8.2-3, glyph glued for now, moved in VL-3c) | WatchLook 1-2; ValueCell 1-2; Viewer 3 |
| VL-3b Send paths | UX | Batch "+" row B1/B2; Execute refusal X1 and the row mark (§7); Watchlist W1/W2 (§6.3); Log guards (§11) | BatchAdd 1-3; WatchLook 3-4; Log 1-2 |
| VL-3c Columns | UX | Device tree and Viewer U1 slot and the fixed mark slot (§4, §8) | DeviceTree 1-2; Viewer 1-2 |
| VL-3d Keys | UX | Editors take Up, Down, Page Up and Page Down; x10; S2 in `stepped`; K1 description; Limits-form stepping (§3.5, §5.3) | ValueLimits 5; Details 3-4; TypedWatch (Page Up) |
| VL-3e Details | UX | R2 in Details and the Batch pane (one UR-1 step); R7; header order; U5 notes (§5.4-7) | Details 6-8 |
| VL-3f Plot | UX | P0 axis title, P2/P3 and the notice; P1 lanes and CSV; Measure Unit column; chip O mark and unit ink (§9.1-5) | TracePlot 1-6 |
| VL-3g Properties | UX | `ValueProperties.qml`; Alt+Enter and "Properties" in five places (§3.7) | DeviceTree 6, plus one per place |
| VL-3h Words | UX | U4 summaries in four places; Watchlist Limits form L1 and units; "Above 50 V"; Viewer TSV unit column; Hex E3/E4 (§4, §6.4-7, §8.5) | DeviceTree 5; WatchLook 5-6; Viewer 4 |
| CL-4 Pin and evidence | client | After each UX train: pin; `--value-limits-check` in run_all extended. The emulated device needs a declared step, a reading past its range, an enum default, and a saved value past a narrowed range for the Batch and Watchlist refusals. Screenshots at 280, 420 and 1,200 px into doc/evidence from the checks (no desktop input); ROADMAP VL-3 corrected and updated | run_all |
| Later | UX, SDK | Problems V1 (after Q1); typed unit suffix (after Q2); range guides with S4-H (after Q3); response limits (SDK first, Q7); Trend T2 after CL-3 | per slice |

VL-3a and VL-3b carry every **must** except the Device tree's and the Viewer's unit slot (VL-3c, also must), so they go first. VL-3c depends on nothing; VL-3d is independent of the others. VL-3g is easiest after VL-3c (the mark slot is shared).

## 14. New strings (all through qsTr; %n where marked)

| Id | Text | Where |
| --- | --- | --- |
| K1 | Up and Down change it by %1. | open editor's accessible description |
| W1 | Not written: %1 = %2. %3 | Watchlist notice; %3 the E words |
| W2 | Not added: %Ln saved values are outside their device's range: %1. | Watchlist notice (%n) |
| X1 | Not executed: item %1, %2 = %3. %4 | Batch notice; %4 the E words |
| N1 | Not sent: %1 | Batch pane line 2; %1 the E words |
| B1/B2 | %1 takes %2 to %3 %4, not %5. · %1 takes %2 to %3, not %4. | Batch "+" row (VL-1's) |
| P0 | %1 | shared axis title (the unit) |
| P1-P3 | VL-1's | lanes, CSV, axis tooltip, notice |
| V1 | %Ln watched values are outside their device's range | Problems (%n), after Q1 |
| T2 | This recording keeps no units. | Trend chip tooltip, after CL-3 |
| L1/L2 | The device declares %1 to %2 %3. · The device declares %1 to %2. | Limits form (VL-1's) |
| R2, R5, R7 | VL-1's | Details and Batch menus, choice list |
| — | Properties · Unit · Range · Step · Default | value properties labels |

Unchanged and reused: E1-E8, H1-H6, D1-D4, O1-O10, R1, R3, R4, R6, C1-C5, A1.

## 15. Check -> decision

| Skill and check | Decision |
| --- | --- |
| qt-ui-design §0 context | desktop, dark, compact, keyboard and mouse, LTR, Theme and Type only; 280, 420 and 1,200 px (§0) |
| qt-ui-design §5 audit severities | findings sorted Critical, Warning, Opportunity (§1) |
| qt-ui-design §1 Proximity, Similarity | one unit slot in all five value tables; digits on one edge (U1, §4, §8) |
| qt-ui-design §1 Recognition over recall | H line in five places; the device's range in the Limits form; the default marked in choice lists (§3.2, §6.4, §5.5) |
| qt-ui-design §1 Error prevention | every send path checks the range: "+" row, Execute, saved values (§3.6, §7, §6.3) |
| qt-ui-design §1 Error prevention: confirm destructive | no dialog for Reset; drafts and the Batch are the review (§3.4) |
| qt-ui-design §1 Allow undo | Batch R2 is one UR-1 step; Watchlist writes keep the irreversible note (§3.4) |
| qt-ui-design §1 Hick's law, Ockham | no Range column in the Device tree or Details, no Step column, no new reset shortcut, Log unchanged (§3.2, §3.4, §11) |
| qt-ui-design §1 Jakob's law | Alt+Enter = Properties as in the Files panel; Page Up and Page Down = ten steps as in a spin box (§3.7, §3.5) |
| qt-ui-design §1 Responsiveness | unit slot and mark slot never give way; header elides bytes and ID before limits (§4, §5.6) |
| qt-ui-design §1.3 keyboard complete; hover is enhancement | value properties on Alt+Enter; H line in descriptions; keys taken by the open editor (§3.7, §3.5) |
| qt-ui-design §1.3 no traps | Escape always leaves an editor and the popover, focus back to the row (§3.5, §3.7) |
| qt-ui-design §1.4 semantic colour, never colour alone | beyond = warning ink + fixed glyph + words; user's refused value = error ink + glyph + words (§3.3) |
| qt-ui-design §1.4 interactive vs decorative colour | warning and error used only for state, never for decoration or units (§2, §3.1) |
| qt-ui-design §2 WCAG contrast | warning 8.60:1 on surfaceWindow, 6.74 on stateHover, 5.23 on stateSelectedInactive, 3.62 on stateSelected, so selectedForeground (7.70) there; textSecondary 8.25/6.47/5.02/3.47, the same; error 10.76, and 4.53 on stateSelected, so error stays on selection (§3.1, §3.3) |
| qt-ui-design §2 Perceivable, Robust | values spoken with units (U6); O words and the H line in descriptions (§5, §6, §8) |
| qt-ui-design §2 Understandable | refusals name the fix: "Enter a number from 0 to 10 V/V." (§3.6) |
| qt-ui-design §1 Doherty / feedback | a refusal shows and is announced at once; Problems resolves after a 2 s hold so it does not flicker (§3.6, §10) |
| frontend-design subject and job | one look everywhere; the refusal stays the one bold moment (§2) |
| frontend-design restraint, reject defaults | no pills, sliders, spinner arrows, per-row reset, range bands, Step column, second axis (§2) |
| frontend-design motion only to draw attention | the beyond glyph never moves with readings (§3.3, §4) |
| frontend-design writing | verbs name the effect: "Write the default", "Reset to default", "Not executed: …", "Not written: …" (§3.4, §14) |
| frontend-design visual structure is information | no Unit column title; columns only where they carry data (U1, §3.2) |
| dataviz one axis | shared axis titled only for one unit; mixed units answered by Stack (§9.1) |
| dataviz text tokens | units, labels and lane names in text inks, never the curve's colour (§9.2, §9.5) |
| dataviz label selectively | one unit per axis, lane or Measure row; figures bare (§9.1-3) |
| dataviz tabular figures in columns | Measure figures bare so digits align (§9.3) |
| dataviz reference lines | future range guides 1.5 px dashed in textSecondary, named, never curve colour (§9.6) |
| dataviz status colours reserved | warning on a chip only with glyph and words (§9.5) |
| dataviz colour last, validator | no hue added, so no palette to validate (§9) |
| VL-1 "nothing is invented" | no implicit step; Limits form not prefilled; old runs show no units (§3.5, §6.4, §9.7) |
