# Multi-series history acceptance

This is local verification, not a CI or physical-hardware qualification.
The whole roadmap remains open; Grafana integration is deferred by the owner.

The implemented slice adds up to 16 historical curves from one run/session,
stable colors, visibility/focus, exact raw cursor values and saved per-curve
`y = k*x + b` display settings. SQL reads remain bounded and serialized. Changing
display settings only reprojects the local cache: raw SQLite data stays intact.

| Source | Verification |
| --- | --- |
| Client `b8be007ff9b7d693c204f6c7f3b28d6e5df0ff75` | Windows Qt 6.12.0 / MinGW 15.1: full runner 42/42 groups; native SQL/QML multi-history 74 checks, 0 failures, 0 Qt warnings |
| Client `1bcb9fefdb393cf32c33ab39b78d5370b391eb23` | Two-file wording followup: Windows HistoryView 1247 checks, 0 failures/warnings; Linux HistoryView 1247 with ASan/UBSan/leak detection |
| Initial Linux working-tree sources mapped to `b8be007` | GCC 13.3 / Qt 6.4.2 Core/Sql: HistoryView 1235, RecordingHistory 745, RecordingStore 351, ProjectState 78; all passed with sanitizers |
| Final client sources | Ordinary Debug build with checks disabled, and Release rebuild passed; pinned internal dependencies |

The full 42-group runner predates the wording followup. Only the targeted host
suite and sanitizer suite were repeated for that followup. The Linux run uses
Core/Sql Qt 6.4.2, not Qt Quick 6.12; prebuilt Qt libraries are uninstrumented.

[acceptance.json](acceptance.json) identifies commits, scope, limits and SHA-256
hashes for every included evidence file. Windows PowerShell logs were converted
from UTF-16 to UTF-8 LF; both original and published byte hashes are recorded.
Original Linux receipts retain their original `clientHead`, captured before the
tested working-tree edits were committed. [source-mapping.json](source-mapping.json)
matches all 13 source hashes in each receipt to the named commit, accounting
explicitly for Windows CRLF checkouts. The original receipts were not rewritten.

The client pins SDK `8af1f45e882c1afe00f68051bb1a2d80b641eee5` and UX
`a182de6779dd51c022cfef3158fcfacb915956fb`. Those revisions also fix confirmed
rename/publication lifetime errors, disconnected operation outcomes, file-view
range handling and overlapping text-search navigation. Separate installed-package
checks covered those library changes; this directory records client history
verification rather than asserting a new combined remote CI result.

Parallel review covered the defined first-party production scopes: 96 client
files, 159 SDK C++ files, 24 maintained SDK Web/generator source or declaration
files, and 130 UX files. Generated/vendor sources were not counted repeatedly;
tests and documentation were selectively reviewed. This is not a claim that
every line of all three repositories was independently audited.

The repeated manual Creator journey for this slice was **not confirmed**:
Computer Use reported a stop by physical Escape. Automated native-window checks
and the ordinary Debug build above are separate results. No physical STM32,
DMA/cache, network hardware or firmware qualification was performed.

Lazy Device-tree previews, an absolute-clock axis, separate lanes/axes,
statistics, history export, saved viewport and retention remain separate work.
