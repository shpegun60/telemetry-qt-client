# Device tree and Details: visual implementation plan

14 November 2026. This is the agreed, bounded window plan following the owner's
screenshots, the designer's actual-window review, the architect's ownership
review, the programmer-consumer journey and an independent skeptic's review.
The reference is the existing Values file viewer, not a new visual system.

## Agreed appearance and behavior

| Area | Decision |
| --- | --- |
| Device tree | One compact tree-table row: **Name, Value, Type, Access**. Hierarchy, disclosure and Watch boxes belong only to Name. Column boundaries stay aligned across depths. |
| Access | Two fixed letters like Device files: `r-`, `rw`, `-w`, `--`. Actual descriptor flags supply them. Full permission words remain accessible without taking row space. |
| Slow previews | No Updated column, age labels or routine TTL-stale dimming. This is a slowly refreshed overview, not the polling/history view. Missing or unavailable data is never replaced by zero. Cache/session invalidation still applies. |
| Details | The same **Name, Value, Type** structure before and after reading. Descriptor definitions initially have an em dash, never a fabricated value from the preview cache. Access and wire size appear once above the table. |
| Actions | Known read-only Fields have Read/Refresh, without a disabled Edit button. Unread writable Fields retain Edit with a read-first explanation. Requests retain explicit Execute once / Call once. |
| Typed editing | Bool and enum choices include the transmitted code. Unknown enum codes remain editable. Integer codes stay exact strings. Float input and its prepared encoded representation remain distinct. |
| Service | Request and owned Response use the same columns. Before a response, a compact neutral response state follows the bounded Request table. Large requests scroll; they do not push controls indefinitely. |
| Operation results | Ordinary completed operations are neutral. Results that need attention retain warning styling, classified from typed results rather than parsed English messages. Accepted and OutcomeUnknown keep their precise wording. |
| Typography and colors | Reuse `Theme` and `Type`, matching Values. Primary Name/Value, quiet Type/header, fixed font for exact values/codes, visible current-row and keyboard focus. No extra cards or permanent explanatory paragraphs. |
| Narrow panes | Preserve real columns and exact editor width. Horizontal scrolling at narrow widths is preferable to a row of concatenated metadata or silently truncated input. Device-tree header resizing works with pointer and keyboard. |

## The row family (later on 14 November 2026)

The owner asked for the tree to borrow values.bin's look, for types and access
in values.bin, and for the three views to read alike; a designer review
(`qt-ui-design`, `frontend-design`) and an architect review followed. Device
tree, descriptor.bin, values.bin and Details' member tables are now one family
of rows. This replaces three rows of the table above:

| Area | Now |
| --- | --- |
| Narrow panes | No view scrolls sideways and no column is resized by hand. Columns are as wide as the texts they have shown, growing only, placed from the right edge with a 12 px gap; when names run short, Access gives way first, then Type narrows, then Type goes. Name and Value stay. |
| Device tree | With previews off (the default since this day) the tree has no Value column: Name, Type, rw. Rows are striped; categories and groups are DemiBold with their count at the right edge ("70", "4 Fields"); a folded struct shows its summary, `{Gain 1, Enabled true, …}`, as values.bin does, and is read once for it while previews are on. |
| Actions | Read, Execute and Call ("Refresh", "Execute once", "Call once" go). |

Also built:

- **A box that says why.** A struct, its members, a write-only Field and a group with nothing the Watchlist can hold keep a box, disabled, with the reason on hover ("The Watchlist can't hold a struct yet: read device.Config in Details."). The provider gives the words through `watchRefusal(index)`; `watchState` is unchanged. S3-A will turn the same boxes on.
- **descriptor.bin** writes a Command's arguments and a Service's signature in Type (`(bool)`, `(f32, f32) -> f32`), the Field's access as rw marks under "rw" (copies and JSON keep the words), and counts at the right edge.
- **values.bin** shows each Field's access in its own two-letter column and keeps Type narrow, so both show at most widths.
- **Details** says in words, in a neutral strip with an Allow changes button, when changes are off; editors take no input meanwhile, so "Enter a valid value." no longer appears for a refusal. A Command or Service with no arguments says "No arguments." with no empty table under a header.

Waiting:

- **Details reads the Field when it is picked** (the designer's third fix: one click instead of two). It is a device read on a click, so it is the owner's call; not built.
- **The change mark** in the tree (a 2 px info line for one reading) needs the previews to keep a change serial; not built.
- **Stale values in italic muted text** in every view, by one rule ("a newer value was expected and did not come"); not built.
- **Editing in the cell** with no Edit mode, and Apply/Cancel only with a draft; not built.
- **S3-A** (struct members watched) and **PV-2** (previews read in groups) are in [ROADMAP.md](ROADMAP.md).

## Implementation order and acceptance

1. **Shared table foundation — implemented and checked.** Replace Device-tree
   prose with four aligned columns; use the same table grammar in Details;
   preserve existing selection/draft guards, preview demand and the one Session
   FIFO. Installed-package checks passed 15/15 on the frozen foundation, with
   729 endpoint UI checks and 84 typed-Watch checks, zero warnings. The final
   UX source compatibility run passed all nine commands, including 2,415
   layout checks, with `-Wall -Wextra -Werror`.
2. **Details actions and keyboard — implemented and checked.** Edit is hidden
   only for known read-only Fields; Read becomes Refresh after an owned read.
   Values and responses support real Up/Down/Left/Right navigation and show
   current-row focus. The empty Service response stays near its Request. Read-only numeric
   values align like Values; editable controls retain normal input behavior.
   The client-style review #16 passed 340 native checks with zero warnings,
   including the read-only Current journey, actual Service calls and keyboard
   focus. The final empty-state follow-up and full client runner passed 361
   Details checks with zero warnings, including centered empty panes at
   320/480/600 px and right-aligned unread numeric placeholders.
3. **Result styling — implemented and checked.** Small optional presentation
   flags derive from existing operation results. Confirmed Write/readback,
   Executed Command and successful Service completion are neutral; Accepted,
   unknown results and failures retain attention styling. No new transport,
   request, queue or operation-state machine was added. Historical outcome
   delivery across disconnect and the explicit no-replay contract remain.
4. **Review actual windows — completed for the exercised states.** Review #16
   produced 22 PNGs in the client's actual TelemetryDark style. The designer
   inspected 19 of them: Current before Read and after receiving `2`, unread
   Config, Boolean request choices, Scale Request and owned Response, and the
   four-column tree with previews on/off. Details was exercised at 320/480/600 px
   and the Device tree at 320/600/900 px, including horizontal scrolling.
   Request/Response rows fit the 380 px window; the compact empty response and
   visible keyboard focus were accepted. Separately, all six final typed-Watch
   captures were inspected at 320/480 px, including exact long-code input and
   popup contrast. The designer also inspected all three final empty-Details
   captures. The default workspace test passed five processes and 48 assertions:
   at 1,360 px, Device tree / Details / Trend occupy 495 / 413 / 442 px; the
   1,000 px layout remains usable. Widths are applied after dock construction
   only for new/reset layouts. Existing saved dock arrangements are preserved.
5. **Deliver one reproducible client — completed locally.** The existing
   `third-party` submodule pins UX `859ba44` and SDK `8af1f45`. Normal Debug and
   verification configurations built without sibling-source overrides. The
   final native runner passed **43/43 groups**; source inventories before and
   after were identical. Computer Use opened the normal Debug application with
   a fresh layout, verified all tree columns without resizing, connected the
   built-in emulator, inspected Current's definition before Read and received
   `2` afterward with Refresh available. This launch used the ordinary Debug
   build; the earlier Qt Creator opening/kit journey remains separately recorded.

Local receipts are retained under
`telemetry-endpoint-previews-2026-11-14-01` in the Codex artifacts directory:
`qt-connection-table-06/summary.json`, `qml-empty-compat-04/summary.json`,
`details-empty-01-acceptance.json`, `client-host-defaults-02/`, and
`client-checks-05.log` with matching `client-checks-05-source-before.json` /
`client-checks-05-source-after.json`. These are local results, not a claim of
new remote CI or hardware qualification.

## Review boundaries

The designer used `frontend-design`, `qt-ui-design` and Qt/QML guidance and
compared actual captures with `ValuesRow.qml` / `ValuesView.qml`. The architect
confirmed that removing age from presentation does not remove cache epoch,
payload ownership or session guards. The programmer-consumer verified real
input and localhost operations rather than a static mockup. The skeptic found
the missing Details keyboard selection models and the misleading blanket
warning color. Keyboard selection/focus and typed result-attention styling
are implemented and checked.

The Preview values toggle is a per-instance preference and is not restored
after restart; it starts off.
These checks cover software windows and local TCP only. They do not qualify
physical STM32 transports or establish market-wide usability superiority.
