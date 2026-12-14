# AC-1: the libraries put in order

The owner, 14 December 2026, after the QML elements were built (DQ-1): "I would not hurry
to use all of this - I want to bring all these libraries into a normal shape." No new
features until this is done, and **no API is frozen before its last step** (S2-B and
API-2 wait for it).

Its rule: a defect is shown by a check that fails first, then repaired where it begins,
once for everyone it concerns, not in the place it was seen.

## 1. What was found, and is true

Two reviews of the night's work named these; each was looked up in the code or made to
fail before it was believed, and what did not fail is said so.

| | Found | Shown by |
| --- | --- | --- |
| 1 | An element whose handler destroys it goes on using itself. Each of the six had a guard of its own, some none | `tests/qml_life`, a segmentation fault 2 of 2; AddressSanitizer names `TelemetryTraces::setSession` |
| 2 | A field whose session was destroyed still says it is available | the same check |
| 3 | A reading is taken by its row alone; which connection and which list it came from, which a frame says, is not looked at | the code only. This row said first that a value went back to the old one after a write, "4 of 4": that was wrong, the check wrote a 7, which its device refuses on purpose. Put right, hearing every change of 24 writes beside a slow Watchlist, it passes on the library as it was and as it is |
| 4 | The reading behind every element stands on the panels' own classes: a whole hidden `DynamicConfiguratorProvider`, 6,700 lines, for each interval, its values taken from a table's roles and texts | the code |
| 5 | The package's configuration is made in the QML directory: recordings alone (`BUILD_CONFIGURATOR=OFF`, `BUILD_RECORDING=ON`) build and cannot be found | the code |
| 6 | Two `TelemetryHistoryPlot`s over one `TelemetryHistory` share its curves, zoom and run, and fight over them | the code |
| 7 | Why a value is missing or a write was not made is said in words only; a program would have to read translated text. A call has `outcome`, nothing else has the like | the code |
| 8 | `TelemetrySession.open()` is TCP only | the code |

## 2. The layers

The engine that polls (`DynamicWatchlist` and the 17 units under it) needs
QtCore and the SDK; only its package ties it to Qt Quick. So it is taken out, not
written again:

```text
presentation   TelemetryUX::configurator, ::dynamic_configurator   panels, plots, the style   (Qt Quick)
elements       TelemetryUX::qml, ::qml_recording                    what QML declares           (Qt Qml)
reading        TelemetryUX::reading                                 who wants which value how often, one typed
                                                                    cache, writes               (Qt Core, SDK)
recording      TelemetryUX::recording                               files                       (Qt Core, Qt Sql)
connection     the SDK
```

- A layer links only what is under it. A target that links QtCore alone has no other
  headers to include, so the compiler holds the rule.
- The panels and the elements are two users of one reading; neither is the other's base.
- The browser's elements (`telemetry-ux/web`) are a presentation of their own over the
  SDK's TypeScript client, in the same repository, and share none of it.
- What a program writes does not change: `import Telemetry`, one target to link.

## 3. Steps

One pull request each, each with its check.

| | | |
| --- | --- | --- |
| AC-1a | One life for every element: `SessionElement`, the contract written down, every signal of every element and of the session heard by handlers that destroy, move and close | [UX #220](https://github.com/shpegun60/telemetry-ux/pull/220) |
| AC-1b | Typed readings: one cache of the newest reading of each value, by when its read began, from whoever read it; a frame of another connection is nobody's; writes of their own; no provider hidden behind an element | |
| AC-1c | The layers as targets, and the package made at the top: every configuration that can be chosen is built, installed and found by a program in CI | |
| AC-1d | A recording opened once, each plot with its own curves, zoom and run; its signals under AC-1a's contract | |
| AC-1e | Reasons a program can compare, beside the words: of a value, a write, a recorder; the same names everywhere | |
| AC-1f | A serial connection declared as a TCP one is | |
| AC-1g | The public API read through once more, the client and the starter on it, then frozen with S2-B | |

For after it: a Batch's memory (BM-1), steps in a row as a Promise, a catalogue of ready
parts.
