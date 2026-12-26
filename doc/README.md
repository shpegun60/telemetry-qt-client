# Documents

## Using the program

| Document | What it holds |
| --- | --- |
| [PROJECTS.md](PROJECTS.md) | New/Open, project storage, local and device files, saved Watchlist names, document restoration and display-name settings |
| [HISTORY.md](HISTORY.md) | Watch history in use: record and stop, what is kept, how Trend reads it |
| [DEVICE_FILES.md](DEVICE_FILES.md) | Device file navigation and viewers: downloads, formats, editing and ownership |
| [CONNECTION_METHODS.md](CONNECTION_METHODS.md) | How the program reaches a device, and how a new way of reaching one is added |
| [RELEASE_NOTES.md](RELEASE_NOTES.md) | What each release holds and what was checked before its tag |

## Design in force

| Document | What it holds |
| --- | --- |
| [WINDOW_DESIGN.md](WINDOW_DESIGN.md) | The program's window: header, menus, docks, the Watch table and Trend, first run |
| [WINDOW_LAYOUT.md](WINDOW_LAYOUT.md) | The accepted layout A, design measurements, host workspace/palette boundaries and the editor-area work still to implement |
| [DEVICE_TREE_AND_DETAILS.md](DEVICE_TREE_AND_DETAILS.md) | Device tree and Details: the agreed window plan |
| [OWN_PROGRAM_WINDOW.md](OWN_PROGRAM_WINDOW.md) | "Your own Qt program": what the window writes and never does, who does what, the keys, what was decided |
| [WATCHLIST_DESIGN.md](WATCHLIST_DESIGN.md) | The Watchlist as Live Expressions: the designer's spec and the decisions taken with it |
| [TREND_AND_PLOT.md](TREND_AND_PLOT.md) | Trend and the live Plot: time, ranges and data, with the owner's choices |
| [RECORDING_STORAGE.md](RECORDING_STORAGE.md) | The recording store a project uses: ownership, storage, values and the reader |
| [SHARED_READING.md](SHARED_READING.md) | One reader per connection for every window that shows values (RD-1): what is shared, what waits |
| [DECLARATIVE_API.md](DECLARATIVE_API.md) | A device's program declared in QML (DQ-1): the rules of every element, Commands, Services, plots, arrays, recording and history, and their order |
| [COLUMNS_IN_EVERY_VIEW.md](COLUMNS_IN_EVERY_VIEW.md) | Columns the user can resize, move, show and hide (CO-1): the designer's spec |
| [LIMITS_IN_EVERY_VIEW.md](LIMITS_IN_EVERY_VIEW.md) | The device's limits wherever a value shows (VL-3): the designer's spec |
| [DETAILS_LAYOUT.md](DETAILS_LAYOUT.md) | Details and the Batch's item pane use their room (DE-3): the agreed layout, every state, the checks, and pictures of the program as built in UX 1.2.0 |
| [CLIENT_CODE_WINDOW.md](CLIENT_CODE_WINDOW.md) | "Create client code": the program with a window (CG-3) and the client's dialog (CG-4), approved with four conditions; every state with its words; not built yet |
| [CLIENT_SYMMETRY.md](CLIENT_SYMMETRY.md) | Why the GUIs use only the Dynamic client while the SDK keeps Static and Dynamic symmetric, and the slices that follow |

## Plan and records

| Document | What it holds |
| --- | --- |
| [ROADMAP.md](ROADMAP.md) | Where Telemetry goes next across its three repositories: the decisions taken, the stages, every slice with its status, how to measure "simpler", the decisions still open |
| [CONSOLIDATION.md](CONSOLIDATION.md) | The libraries put in order before any API is frozen (AC-1): what was found and by which check, the layers, the steps |
| [AC1H_DECISIONS.md](AC1H_DECISIONS.md) | The owner's decisions on the three libraries' read-through (AC-1h, 2026-12-20): what is done, with which conditions, and what is not |
| [AC1H_API_DESIGN.md](AC1H_API_DESIGN.md) | The API shape before the freeze: one client API, names, typed panel contracts with their signatures, one way to open a transport |
| [WATCHLIST_SCALE.md](WATCHLIST_SCALE.md) | The Watchlist measured at 32, 256 and 1024 values (WL-6): cycle time, exchanges, processor and GUI lag, what owns an exchange's 5 ms on TCP, and what would change it |
| [MARKET_COMPARISON.md](MARKET_COMPARISON.md) | Telemetry against the tools that do the same jobs: gaps, workflows, what not to copy; requirements for plots and calibration |
| [ARCHITECTURE_REVIEW.md](ARCHITECTURE_REVIEW.md) | The review that split Telemetry into three repositories, kept as a record |

`evidence/` holds the measurements and receipts the documents refer to.
