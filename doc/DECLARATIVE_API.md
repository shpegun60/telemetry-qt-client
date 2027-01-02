# DQ-1: a device's program declared in QML

Design, 14 December 2026. The owner, the same day, after `TelemetryField` was
built: "and how do I show a plot if I want one?", "and the commands and the
services?", "a declarative API for all of this has to be thought through", and of
recording: "could some database be attached to the plots, or better not, let that
be in the client?" Nothing here is built but §1. The elements live in telemetry-ux;
the client is their largest user, not their owner.

It was settled as a whole before it was frozen (S2-B, API-2): one name per
idea, one way to say a refusal, one reader behind all of them. The freeze is done
([AC-1](CONSOLIDATION.md), AC-1i): this document now
rests on the frozen SDK 1.0.0 (`d0722a1`) and UX 1.0.0 (`ed11b2b`) APIs, the
elements named here being part of UX's, with 28 of its QML files marked `internal`
but none of these.

Built since, 14 December 2026: Commands and Services (§3.1), the reader (§3.2), the
plot (§3.3), arrays (§3.4), recording and history (§3.5) and the style's controls. The
elements as they are: telemetry-ux
[doc/QmlElements.md](https://github.com/shpegun60/telemetry-ux/blob/main/doc/QmlElements.md). Where a section was settled otherwise while
it was built, it says what is.

## 1. What there is

`import Telemetry`, one target `TelemetryUX::qml` (S1-B to S1-D, December 2026):

| | |
| --- | --- |
| `TelemetrySession` | the connection, its words, the panels' provider |
| `TelemetryWindow` | a window in the panels' colours |
| `TelemetryField` | one value by its path: read, shown, written |

and every panel of `Telemetry.UX`, which takes `provider: dev.provider`.

For a plot today a program writes `TracePlot { provider: dev.provider; traces:
dev.provider.watchTraces }`, calls `plotPaths([...])` and starts the Watchlist by
hand. A Command or a Service has only its panel, or C++.

## 2. Rules for every element

They come from `TelemetryField`, where most of them were learned by breaking them.

1. **`session` and `path` say which.** Nothing is started by hand. What an element
   asks for ends with the element.
2. **Nothing is refused silently.** Every element has `available` and `problem` in
   words; what asks the device for something has `busy` and says how it ended.
3. **Each property has a change signal of its own.** With one for all, a slider
   went back to its old place when its own write began.
4. **What the device says and what a person asks are two properties.** `value` is
   the device's; a control binds to `wanted`.
5. **A refusal stays said** until the next request, not until the next reading.
6. **An element is told from a turn of the event loop of its own.** What a handler
   does - destroy an element, change a path, end the session - finds nothing in the
   middle of its work.
7. **`allowChanges` is the program's one gate**, for writes, Commands and Services.
   A panel still asks the person for each connection.
8. **An element is a thin face over an engine the panels use too.** No second codec,
   reader or plot is written for QML.

## 3. The elements

Non-visual ones bind to any widget; visual ones are ready. A program may use
either without the other.

### 3.1 Commands and Services

```qml
TelemetryCommand { id: restart; session: dev; path: "system/Restart" }
Button { text: qsTr("Restart"); enabled: restart.available && !restart.busy; onClicked: restart.press() }

TelemetryService { id: scale; session: dev; path: "control/Scale" }
Button { onClicked: scale.press({ value: 2, factor: 3 }) }
Label { text: scale.response?.result ?? "–" }
```

| Both | |
| --- | --- |
| `press(request)` | for a button: where the device wants a person asked about this one, or it may have run already, it asks first, with the panels' own question, and sends at *Run* (new after UX 1.17.0, may still change) |
| `execute(request)`, `call(request)` | for what the program sends by itself, from a timer or one after another: they ask nobody |
| `available`, `problem` | the device has it and the session allows changes; if not, why |
| `busy` | a call is on its way; a second one meanwhile is refused, not queued: a Command is not a slider |
| `outcome` | `None`, `Done`, `Accepted` (the device took the Command and has not said it is finished), `Refused`, `Unknown` - **`Unknown` when the reply was lost: it may have run**, and nothing repeats it by itself |
| `outcomeText` | the same in the panels' words |
| `finished()` | once for every call, with its own outcome, before another call changes anything; another path or session drops a call on its way and its end is not told |

`execute()` and `call()` take the request as an object by its members' names; a member
missing or misspelt is refused before anything is sent. `TelemetryService` has `response`,
an object by the reply's members, kept until the next answer.

Over `ConnectionSession::endpoint(path).call(request)`, which encodes by the
device's schema and says why a value does not fit.

### 3.2 The reading behind them: one reader, each at its own pace

Today three readers may ask one device: the Watchlist, the Plot's own curves
(RD-1a), the fields. Two widgets on one path are one read, but a field and a
Watchlist row on one path are two. A plot at 100 ms, an array at 200 ms and a
recorder at 1 s would each add one more. This is the third window RD-1c waited for
([SHARED_READING.md §6a](SHARED_READING.md#6a-the-slices-weighed-again-13-december-2026)).

- A `TelemetrySession` has one reader. An element gives it an **interest**: its paths,
  its interval, and whether it must go on while nothing shows it (a recorder must).
- **A path is read once, at the shortest interval anyone asks for**, and everyone who
  asked gets every reading of it.
- **Lanes, not a new planner.** Paths of one interval are one lane, and a lane is the
  Watchlist's machinery as it is - grouped reads, portions, reconnects, read-back -
  as the fields' reader and the Plot's curves are already. A path the panels'
  Watchlist reads at least as often is taken from it, as RD-1a does.
- A value stays where it was while its reading moves from one place to another: a
  Watchlist started or stopped never leaves a field without a value.
- **The push stays the panels' Watchlist's.** With none running the quickest lane could
  take it; until that is measured the lanes poll.
- The check counts what the device is asked: a field, a curve, a recorder and a
  Watchlist row on one path are one read a cycle.

### 3.3 A plot

```qml
TelemetryPlot {
    session: dev
    interval: 100
    timeSpan: 60000
    paths: ["measure/Voltage", "measure/Current"]
}

TelemetryPlot {
    session: dev
    TelemetryCurve { path: "measure/Voltage"; color: "#58a6ff" }
    TelemetryCurve { path: "measure/Current"; multiplier: 10 }
}
```

`TracePlot`, with its cursor, zoom, lanes, limits and Measure, over readings of its
own: no Watchlist behind it and none started. `paths` for the short way,
`TelemetryCurve` for a look of one's own; both bindable. Sixteen curves, as the Plot
has. The last ten minutes in memory, nothing on the disk.

The curves are the program's: none is taken off or dropped on by hand. The looks, the
view and Measure are the person's. `TelemetryTraces` is the same without the picture,
for a `TracePlot` laid out by the program. Left for a need: a curve's own name in
place of its path, which the chips, Measure, the lanes and the CSV would all have to
say, and the graph alone with no controls, for a panel on a wall.

### 3.4 An array: an oscillogram, a spectrum

```qml
TelemetryArray { id: wave; session: dev; path: "scope/Samples"; interval: 200 }
TelemetryArrayPlot { array: wave; step: 1 / 31250; stepUnit: "s" }
```

`TelemetryArray` is a whole array Field read at once: `values`, `count`, `unit`,
`available`. `TelemetryArrayPlot` draws it against its index, or `first + i * step`:
`form` `TelemetryArrayPlot.Line` or `TelemetryArrayPlot.Bars`, so a spectrum the device
computed is drawn as one.

- One reading of it is one request, so its samples are what the device's getter gave
  in one call. That they belong together is the firmware's to ensure; the page says how.
- An array past one transfer waits for FP-1.
- **A spectrum computed here** (`transform: Spectrum`, its window and scaling) is a later
  slice of its own: an amplitude spectrum read wrongly is worse than none.

### 3.5 Recording and history, an optional component

```qml
import Telemetry.Recording

TelemetryRecorder {
    id: recorder
    session: dev
    file: "measurements.sqlite"
    paths: ["measure/Voltage", "measure/Current"]
    interval: 100
    active: true
}
TelemetryHistory { id: past; file: recorder.file }
TelemetryHistoryPlot { history: past; paths: ["measure/Voltage"] }
```

The answer to the owner's question: **in the library, beside the plot and not in
it.** A plot never knows how readings are stored; a recorder works with no plot open.
Left in the client alone, every program would write its own.

- **Targets of their own**: `TelemetryUX::recording`, the engine, which needs no QML, and
  `TelemetryUX::qml_recording`, the elements over it. A program without them links no
  `Qt6::Sql`. A split between "recording" and "SQLite" is made when there is a second
  store to put behind it. CSV stays what it is, an export.
- **The engine is moved, not written again**: `RecordingStore`, `RecordingHistory` and
  `RecordedTraces`, some 3,500 lines with the first two's checks. They took a file only
  as `devices/<source>/recordings/<name>.sqlite` in a project: they take a folder and a
  name in it now, and that layout is the client's to check (`projectRecording()`). Left
  here: `ProjectTraces`, the traces over the open project, `WatchRecording`, the
  Watchlist's recording, and `ProjectRecordings`.
- **The same file format**, version 6: exact values, units and ranges with them. The
  client opens what any program recorded.
- **`active` is a wish, not an event.** It records while there is a device; the
  connection back, it goes on as a new session of the same run, and the time between
  stays a gap. Another device at the address is another run. Each value is kept at the
  recorder's own interval, however often others have it read. (The client's own recording ends at a disconnect, as the owner asked of
  the window; a program that runs alone for a week needs the other.)
- **A disk that does not keep up, or is full, stops it with `problem`**; nothing is
  dropped without a word, and it is tried again after ten seconds. `keepDays` and `maxBytes` come with R-1.
- `file` without a directory is in the program's own data folder, never in whatever
  directory it was started from.

What stays the client's: projects, which run is shown, import and export, clearing,
every window.

## 4. What it does not do

- **No fourth repository.** telemetry-ux is the component library.
- **No PostgreSQL, InfluxDB or MQTT** until someone has one; the recorder's engine has
  one place where the next store would go.
- **No dashboard editor** (DB-1 waits for a talk with the owner), no gauges: a gauge is
  Qt Quick over a `TelemetryField`.
- **No second client at the device.** One at a time, as the owner decided.

## 5. The client as a user of it

The client uses the same engines: the reader, the recording component after its
move, the panels. Its windows do not become `TelemetryPlot`s: they share one
provider's selection, steps and project, which a declared element does not have. The
rule is the other way round: **nothing a program needs lives only in the client.**

## 6. Slices

Each with its check, its words in `YourDeviceIn15Minutes.md` or a page beside it, and
the starter as its first user.

| | | Needs |
| --- | --- | --- |
| DQ-1a | `TelemetryCommand`, `TelemetryService`; the starter gets its Restart button. *Built ([UX #213](https://github.com/shpegun60/telemetry-ux/pull/213))* | S1-C |
| DQ-1b | One reader with interests and lanes; `TelemetryField` moved onto it; the device's count of reads. *Built ([UX #214](https://github.com/shpegun60/telemetry-ux/pull/214))* | DQ-1a |
| DQ-1c | `TelemetryPlot`, `TelemetryCurve`, `TelemetryTraces`. *Built ([UX #214](https://github.com/shpegun60/telemetry-ux/pull/214))* | DQ-1b |
| DQ-1d | `TelemetryArray`, `TelemetryArrayPlot` (line and bars). *Built ([UX #219](https://github.com/shpegun60/telemetry-ux/pull/219))* | DQ-1b |
| DQ-1e | The recording engine moved to telemetry-ux as `TelemetryUX::recording`; the client uses it and nothing a person sees changes. *Built ([UX #215](https://github.com/shpegun60/telemetry-ux/pull/215) and here)* | - |
| DQ-1f | `TelemetryRecorder`, `TelemetryHistory`, `TelemetryHistoryPlot`; `RecordedTraces` moved with them. *Built ([UX #219](https://github.com/shpegun60/telemetry-ux/pull/219) and here)* | DQ-1b, DQ-1c, DQ-1e |
| DQ-1g | The controls `TelemetryDark` lacks and a program of one's own takes first: Switch, RadioButton, ProgressBar, Dial, RangeSlider, TextArea, GroupBox. *Built ([UX #219](https://github.com/shpegun60/telemetry-ux/pull/219))* | S1-D |
| DQ-1h | The family read through as a whole by its names, refusals and pages. *Built ([UX #219](https://github.com/shpegun60/telemetry-ux/pull/219)): `error` and `history` renamed to what they are elsewhere, `reconnectInterval` for a program nobody watches, one page held to the installed types.* Frozen with UX 1.0.0 (`ed11b2b`), whose `api/listing.txt` holds the elements' types, properties, signals and methods | all |

Noted and not planned: a spectrum computed here, the push for a lane, a QML element
for a device's files. And two ideas of 14 December 2026, for when the family stands:

- **Steps in a row as a Promise.** `dev.call("system/Restart")`, `dev.write(path, value)`
  and `dev.read(path)` returning a JavaScript Promise, for a procedure - start, wait,
  check, set - that signals make unreadable. Over the same calls and the same
  outcomes; what rejects and what resolves is the question (a lost reply is neither).
  `finished()` telling each call's own outcome is what it would stand on.
- **A catalogue of ready parts** (assets): gauges, indicators and small panels over a
  `TelemetryField`, to copy or to import. A dashboard (DB-1) would draw from it, so it
  waits for the same talk with the owner.
