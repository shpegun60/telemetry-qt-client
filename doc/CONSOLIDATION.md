# AC-1: the libraries put in order

The owner, 14 December 2026, after the QML elements were built (DQ-1): "I would not hurry
to use all of this - I want to bring all these libraries into a normal shape." No new
features until this is done, and **no API is frozen before its last step** (S2-B and
API-2 wait for it). Since AC-1i's freeze the SDK and the UX hold their 1.0.0 APIs;
the client is a release candidate (1.1.0).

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

- A panel that shows a picture of its own, a plot of a history, has its own state. What it
  is a picture of - a session, a file - has none of it.

## 3. Steps

One pull request each, each with its check.

| | | |
| --- | --- | --- |
| AC-1a | One life for every element: `SessionElement`, the contract written down, every signal of every element and of the session heard by handlers that destroy, move and close | [UX #220](https://github.com/shpegun60/telemetry-ux/pull/220) |
| AC-1b | Typed readings: one cache of the newest reading of each value, by when its read began, from whoever read it; a frame of another connection is nobody's; writes of their own; no provider hidden behind an element | [UX #222](https://github.com/shpegun60/telemetry-ux/pull/222) |
| AC-1c | The layers as targets ([Layers.md](https://github.com/shpegun60/telemetry-ux/blob/main/doc/Layers.md)), and the package made at the top: every configuration that can be chosen is built, installed and found by a program in CI | UX #222 |
| AC-1d | A recording opened once, each plot with its own curves, zoom and run; its signals under AC-1a's contract | UX #222 |
| AC-1e | Reasons a program can compare, beside the words: `status` of every element and the session, `writeOutcome`, one set of names (`Telemetry.NoDevice`) | [UX #223](https://github.com/shpegun60/telemetry-ux/pull/223) |
| AC-1f | A Batch's memory (BM-1): what holds gigabytes found by measuring, then repaired. Not the Undo: the Batch's list said at every add that all of it had changed, and each view made all its rows again. The same fill, 9,224 MB and 150 s before, 407 MB and 44 s after | [UX #224](https://github.com/shpegun60/telemetry-ux/pull/224) |
| AC-1g | A serial connection, declared (section 4): the SDK's session takes a transport it is given, `SerialLink` in QML over it | [SDK #130](https://github.com/shpegun60/telemetry-sdk/pull/130), [UX #225](https://github.com/shpegun60/telemetry-ux/pull/225); the run on the NUCLEO board waits for the board |
| AC-1h | All three repositories read through as one: modules and what depends on what, the same thing named and behaving alike in the Static and Dynamic clients and in QML, what is written twice, memory and time, documents against the code. The owner's decisions of 2026-12-20 ([AC1H_DECISIONS.md](AC1H_DECISIONS.md)): lines of code are not the measure; a stable, modular library convenient for years. The API shape before the freeze, approved: [AC1H_API_DESIGN.md](AC1H_API_DESIGN.md) | done: SDK #119-#141, UX #226-#258, client #193-#195 |
| AC-1i | Everything qualified once more, the client and the starter on it, then the API frozen with S2-B | in progress. Done: the freeze and the documents (SDK #142-#145, UX #259-#262), the client on the final pair (this pull request: SDK 1.0.0 `d0722a1`, UX 1.0.0 `15eb6e0`, client 1.1.0 as a release candidate). Left: the client's GUI gate, the stack on a Cortex-M7 (NUCLEO), serial on the NUCLEO, green CI, then the tags. No tag exists yet |

Nothing new is begun before AC-1i: steps in a row as a Promise, a catalogue of ready
parts, a dashboard, themes, more for the browser, Fields larger than one transfer.

## 4. A serial connection, declared

`host` and `port` stay: the short way to what most programs have. Any other way to a
device is a link, declared beside the session in a module of its own:

```qml
import Telemetry
import Telemetry.Serial

TelemetrySession { id: dev; link: SerialLink { portName: "COM6"; baudRate: 115200 } }
```

- `link` null, as it is by default, is TCP at `host` and `port`. A link is settings, not a
  connection: a change is for the next `open()`, as an address' is. `open()`, `close()`,
  `autoConnect`, `reconnectInterval`, `status` and `problem` do not know which it is.
- `SerialLink.ports` lists what this computer has; `problem` says what is missing before
  anything is opened ("COM6 is not there").
- `TelemetryUX::qml_serial`, a component of its own: a program without it links no Qt
  SerialPort and needs no COBS.
- It needs one thing of the SDK: `ConnectionSession` takes a transport it is given,
  where today it makes its own TCP one ([CONNECTION_METHODS.md](CONNECTION_METHODS.md),
  step 3). Nothing in the QML API changes with it but the new property.

## 5. Found on the way

- The first version of AC-1b read a descriptor that was freed with its connection: the
  Plot had kept the numbering of its values. CI's AddressSanitizer found it; the panels'
  suites run under the sanitizers before a push now, not only in CI.
- The package's QML directory was Qt's own where Qt had not been looked for before: a
  package's prefix is replaced by the next one looked for.
- A write that waited behind another when the connection ended said the device had not
  confirmed it. It was never sent, and says that.
