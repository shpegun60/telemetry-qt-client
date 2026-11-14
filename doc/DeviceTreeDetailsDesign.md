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

At 320 px, horizontal scrolling can temporarily hide Name while inspecting a
far-right column. A frozen Name column or a compact-width preset is a possible
later improvement, not a promise that the current renderer already has it.
Tree header widths and the Preview values toggle are currently per-instance
preferences and are not restored after restart; saved dock layouts are distinct
from these column preferences.
These checks cover software windows and local TCP only. They do not qualify
physical STM32 transports or establish market-wide usability superiority.
