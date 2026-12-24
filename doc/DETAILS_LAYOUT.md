# DE-3: Details and the Batch's item pane use their room

Base: UX 1.1.0 (`57c6c9e`); 100 %, 1 em = 13.33 px. The owner said yes to layout A of [`de3-panel.png`](evidence/details-layout-2026-12-23/de3-panel.png): the facts beside the table, the free room in
the last column, an array's facts above. The states: **[`de3-states-1100.png`](evidence/details-layout-2026-12-23/de3-states-1100.png), [`de3-states-700.png`](evidence/details-layout-2026-12-23/de3-states-700.png)**. All are drawings by the panel's own width rules; nothing was run in the real panel.

**One thing differs from the approved picture:** the status keeps its own line at 1,100 px too, so Config ends at **172 px, not 153** (today 250).
In the title row a refusal is cut as soon as the path is long, the words are translated or the protocol's term is shown (last panel of the 1,100 picture).

```
from 52 em (693 px), when the table fits whole beside the facts        | else, and every array
demo/adc/Config           [Cancel] [Apply] [Read, grey]                | demo/adc/Config  [Cancel] [Apply] [Read]
(!) Apply refused 21:02:14 · the device does not take these values     | (!) Apply refused 21:02:14 · the device ...
Name             Value | Range      | Type        | Kind    Field, ... | Field · 4 bytes · read and write · ID
v {} Config            |            | adc::Config | Size    4 bytes    | Modbus Holding 0x0005-0x0007 · ...
|  o RateHz  [2000] Hz | 1 to 50000 | u16         | ID      5:0 (0x..) | Name       Value | Range      | Type
|  Not applied · device holds 1000 Hz             | Modbus  Holding .. | v {} Config      |            |
```

## The rule

1. **Table** (everything but arrays): heading, rule, rows and stripes run to the table's edge. Name ends at 14 em or at its longest name, the later; Value
   and Range keep their own widths; the last column, Range or Type, takes the rest and stores no width. An enum ends on the digits' line.
2. **Facts**: a column 16.5 em wide at the right edge, the same for every Field, Command and Service, label 4.5 em, one fact a line, long text wraps.
3. **Beside or above**: beside when the panel has 52 em and the longest name, the widest value, the range and the whole type fit beside them; else above, on one
   line when both lines fit. Counted from the **type**: every row, folded or not, and the widest text a value of that type can have. So a read, an
   edit, unfolding or a dragged line never moves the facts, and beside them nothing in the table is cut; a wide stored width gives way first.
4. **Facts leave out type, members and range while the table shows them.** A Command's and a Service's type names stay.
5. **Title row, from the right**: Read, Execute or Call, always at the panel's edge, always there; left of it one place for either the notice
   "Changes are off…" with Allow changes, or Cancel and Apply. **While editing Read stays, grey** (1.1.0 puts Apply where Read was: a hand used to Read would write).
6. **Status**: its own line under the title at every width, with its glyph, across the whole panel. It never shares a row with a button.
7. The gap above the first table is 8 px, not 16. An array's table stays exactly as in 1.1.0; 4-7 apply to it.

**A long status.** At 700 px it holds about 125 characters; the long one drawn, with its term, has 102. A longer or translated one wraps to a second line, as in 1.1.0; past two
the tooltip has the whole, and the spoken text always. Then the table goes 16 px down; the buttons stay. A value's own refusal stands under that value, in words.

**Focus.** A button that appears never takes it. A button that goes, or turns grey while it has it, gives it to the table's current row, never to its
neighbour, so a second Enter cannot read, write or execute; after Apply, taken or refused, it is on the value edited.
A Command without arguments: from Allow changes to the panel, not to Execute. Tab: path, Allow changes or Cancel and Apply, Read, table.

## The states, at 700 and 1,100 px alike (first row, buttons and facts at the same place in all)

| State | Title row | Status | Table |
| --- | --- | --- | --- |
| Editing | Cancel, Apply, Read grey | Edited, not applied · 1 change | 2 px mark on the row |
| Editing in the Batch | Read and Write, as before | Not written yet · Execute Batch writes it | the same mark; no Cancel or Apply |
| Device refused a write | the same as editing | (!) Apply refused 21:02:14 · the device does not take these values | "Not applied · device holds 1000 Hz" under the value |
| Value past the range | Apply grey | Edited, not applied · 1 change | red frame, "Enter a whole number from 1 to 50000 Hz." |
| Command refused | Execute | (!) Execute refused 21:03:40 · the device does not take these arguments | arguments stay |
| Link broke | Read grey | (!) Connection dropped 21:07:12 | last values, italic and muted; "From the read at 21:01:29." |
| Link broke, Batch | Read and Write grey | From an earlier connection; never sent again. | the item's values; facts stay |
| Locked with a change waiting | Allow changes, Cancel, Apply grey, Read grey | … · changes are off | mark stays, no frames |

- "Refused: 60000 is above 50000" is not said by 1.1.0: a number past the range is stopped in its row by the words above. The other texts are the code's, except *Connection dropped* and *· changes are off*, which are new.
- **The link broke: 1.1.0 has no such state.** It empties Details ("Select a Field…"), and the Batch's facts shrink to "Item 1 · write". To keep title, values and facts
  the provider must hold them after the session ends: work of its own, not layout. A waiting change is lost as today; the status says "· 1 change was not applied". On the same device again: the path is picked and read once.
- Read from the code, not run: 1.1.0 leaves Apply on while the open editor shows a number past the range. It should be grey.
- The Batch's notice names the whole path and does not fit at 700. Shorter: "Changes are off. Allow changes to write this Field."

## Where a condition meets a limit

- **Nested structures** were "as in 1.1.0" here; that broke "facts above only when short of room". Now they follow rules 1-3 like the rest, and so do long enum names. The one drawn has names
  to 245 px and a type of 172 px: beside at 1,100, above at 700, where scopes shorten to `…::` as in 1.1.0.
- **Nothing jumps** holds for the title row, the facts and the first row. A line under a value moves the rows below it by 20 px, as in 1.1.0.
- **Buttons**: under about 335 px three do not fit beside a six-letter title, so Read goes while editing, as in 1.1.0. The notice is a strip under the facts below 613 (Config) to 660 px (Measure); the locked state below about 445.

## Widths and heights

Name ends / value x+width / range x+width / type from-to. The Batch's pane has the same numbers.

| Panel (table) | Config | Gain | Scale, request = response | Measure |
| --- | --- | --- | --- | --- |
| 320 (320) | 142 / 154+81 / 247+67 / – | 142 / 154+100 / 266+48 / – | 172 / 184+130 / – / – | 187 / 199+56 / – / 267-314 |
| 480 (480) | 187 / 199+81 / 292+67 / 371-474 | 187 / 199+100 / 311+48 / 371-474 | 187 / 199+130 / 341+54 / 407-474 | 187 / 199+56 / – / 267-474 |
| 700 (456), 1,100 (856), 1,600 (1,356) | the same, type to 450, 850, 1,350 | the same | the same | the same |
| Height to the last row, today → 700 and 1,100 | 250 → 172 | 184 → 106, Batch 130 → 106 | 228 → 188 | 206 → 128 |

**A dragged line** moves the column on its left; those between ride along and Type gives, down to its whole text; leftwards the nearest with room gives.
`ColumnHeader` can do it: Name `resizable`, the last text column `flex`, `fromRight` false. **A double click** fits the column on the left; if it is already so, the one on the right.
**One value (Gain)** keeps a table of one row, with its name (DE-4): the value, its editor and its refusal stay where the next endpoint has them.

## Decided against

Status in the title row, or there only while short: its place would depend on the path. Apply in Read's place. A room for a second status line, always kept: 16 px empty for a rare case.
Room shared between columns (Value 100 px from its name), Type at the far edge (420 px hole), Name taking the rest, the button beside the title, facts beside an array, a form of its own for one value.

## For the implementer

`details/EndpointPanel.qml`: `form` (780), title row (1914), `endpointStatus` (2040), `endpointIdentity` (2114), `endpointRefusal` (2185), two `Layout.maximumWidth` (2236, 2553); `ValueCell.qml` for the enum.
Provider: `compactForm` becomes "no array inside"; the widest name, value and type from the type; the Modbus line in parts. Public additions, so a minor release; a host without them gets the facts above.
Checks, failing on 1.1.0: the x of every button equal over all states and over a status of 0, 60 and 200 characters, at 700 and 1,100; first row's y equal over the states (one-line status);
nothing in the table cut while the facts are beside; facts 16.5 em wide for every kind; facts' place equal before and after a read, an edit, a fold and a drag; focus after Apply, Cancel, Allow changes and a lost link; an array's table equal to 1.1.0.
To change: `formWidthByType()`, `DetailsLayout.cpp` 598 and 942-956, `IndependentDetails.cpp` 293, any check that wants Read hidden while editing, MIGRATION.

## Agreed

The owner agreed with the layout, the states, the status on its own line and the values kept after the link breaks, on 23 December 2026. The design is closed; no further
picture is asked for, the result is shown as screenshots of the program. Added by the owner, not drawn (rows DE-3 and DE-5 of the [ROADMAP](ROADMAP.md)):

1. A write sent and never answered: "Unknown: sent 21:07:12, no answer. Read to see what the device holds". The number typed stays in sight, not as the device's value; the write is not repeated by itself.
2. A waiting change is **not** lost when the link breaks, as the table of states above says of 1.1.0, and is not sent by itself after connecting again.
3. "device holds" only after a real read, else "last read".
4. In the Batch, words that say whether the item was sent, instead of "never sent again".

## Built

UX 1.2.0, [#270](https://github.com/shpegun60/telemetry-ux/pull/270). Pictures of the program: a Field at
[1,100](evidence/details-layout-2026-12-24/program-field-1100.png) and
[700 pixels](evidence/details-layout-2026-12-24/program-field-700.png),
[a Command and a Service](evidence/details-layout-2026-12-24/program-calls-700.png),
[the Batch's item](evidence/details-layout-2026-12-24/program-batch-1100.png). Where it differs from the drawing:

- Value is as wide as its **type** needs, not the value on show: by the drawing's rule the first read moved Range and Type by 22 px. At 1,100 px Config's Range starts 35 px further right than drawn.
- The Modbus facts of a Command and a Service take up to eight lines, not three: what a master writes, then what it reads back.
- What is said under a value starts under the name, not at the Range column.
- Below about 336 px Read goes; below about 650 px the notice that changes are off has a row of its own. Long names (Settings) have the facts beside them from about 960 px.
- "Connection dropped" is said after a Disconnect by hand too.

## Check -> decision

| Check (skill) | Decision |
| --- | --- |
| Error prevention (qt-ui-design) | Read keeps its place; focus never lands on a neighbour button; Apply grey over a wrong value |
| Wayfinding, spatial consistency (qt-ui-design) | Every button, the facts and the first row at one place in all states |
| Recoverable errors: what, why, what next (qt-ui-design §2; frontend-design, writing) | Refusal whole on its line; the value's own under the value |
| Never colour alone (qt-ui-design §2) | Glyph and words for a refusal, italic and a dated line for old values, a mark for a change |
| Text expansion 30-40 % (qt-ui-design §1.5) | Status has a whole row and wraps |
| Proximity; inverted pyramid (qt-ui-design) | Value by its name; values under the title, facts aside |
| Jakob's law; uniform connectedness (qt-ui-design) | Last column stretches; stripes to the edge |
| Responsiveness; keyboard (qt-ui-design) | Facts above when short; Tab in reading order |
| Structure is information; say it once (frontend-design) | Labelled facts; type and range only in the table |
| Remove one accessory (frontend-design) | No Cancel or Apply in the Batch, no notice beside a draft |
| Text in text tokens; one edge for a column's values (dataviz) | No new colour; enum, bool and digits end together |
