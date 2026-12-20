# AC-1h: the owner's decisions (2026-12-20)

The aim is a stable, modular SDK that is convenient to use for years, not a smaller one.
Lines of code are not the measure. No new refactoring tasks beyond these without the owner's
approval. The owner's working client stays on its pinned SDK and UX until the end.
Every SDK change runs the whole Cortex-M7 job before merge: in CI on every pull request (SDK #124), and locally in WSL with arm-none-eabi GCC 13.2 while it is being made.

The finding IDs (S-n SDK, U-n UX C++, Q-n UX QML and client) refer to the three read-through reports of 2026-12-19, kept outside the repositories; the API shape for items 5, 6, 10, 11 and 13 is [AC1H_API_DESIGN.md](AC1H_API_DESIGN.md).

| # | Item | Decision |
| --- | --- | --- |
| 1 | qmake (S-3) | Remove, but keep integrating the SDK by hand into embedded projects without CMake (STM32CubeIDE): the list of sources and include directories per component is **generated from CMake**, never kept by hand beside it, and CI checks the generated list against the build. |
| 2 | Pre-ReadMany experiments (S-1) | Archive the ReadMany mapping prototype and the read comparison; keep their measured results for a future protocol audit. |
| 3 | Components (S-12) | Fewer CMake components, not a monolith: selective use of features on an MCU stays, no worse Flash, RAM or stack. Conceptual top level: core (model, reflection, codec), resource, wire, client, dynamic_client, workbench, integration (servers, transport adapters); not a rename requirement. |
| 4 | Serial on LinkTransport (S-7) | Yes; a serial trace golden first; verified on the NUCLEO board. |
| 5 | One way to open a transport (S-13) | One opening API, but ReadMany and Batch stay independent capabilities a device may or may not have. |
| 6 | One client API (S-15) | Yes, one of the most important changes before the freeze: one ValueStatus, one set of operation names in all four clients. |
| 7 | JS to TypeScript (S-10) | Yes: one source instead of hand-synchronised declarations. |
| 8 | Stale documents (S-5) | Archive; keep current documents and the history of measurements. |
| 9 | Old Trend (U-2) | Remove only after the live Plot is shown to be functionally equivalent; the history plots stay. |
| 10 | Names before the freeze (U-16) | Yes, now. |
| 11 | Unused panel API (Q-5, D-1) | Selectively: keep useful extension points even if our own client does not use them. |
| 12 | One Theme palette (Q-8) | Yes; components work in a plain ApplicationWindow. |
| 13 | Typed provider (D-3) | Yes, but split by capability (values read/write; Commands and Services; plot data; Batch), not one large mandatory interface; a panel works with someone's own backend, even without the Telemetry protocol. |
| 14 | Workbench without a session (U-7) | Keep; do not refactor. |

Not redone: S-6 and S-8 (reverted in SDK #123), and the other review findings outside this table.

After AC-1h: AC-1i, qualification of all three repositories, documents updated, API frozen.

Follow-ups the owner's reviewer asked for (2026-12-20): the path scan of UX #227 measured and restored (early exits, no allocation); no new global audit.

Q12 of the design (feeding the Plot from one's own samples) was decided on 2026-12-20: `append(path, reading)` and `append(path, readings)` under the live window and memory cap, each reading with its own time.
