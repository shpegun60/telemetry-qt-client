# AC-1h: the API shape to settle before the freeze (design for the owner's approval)

> **Approved by the owner on 2026-12-20 and built in AC-1h** (SDK #119-#141, UX #226-#258, client #193-#195).
> Kept as the record of the design; the code and its documents are the current reference.

> Written for the owner's approval before the API freeze (AC-1h, 2026-12-20). The decisions it follows are in
> [AC1H_DECISIONS.md](AC1H_DECISIONS.md); the plan is [CONSOLIDATION.md](CONSOLIDATION.md). Links point at the
> revisions the design was read at, so their line numbers hold.

Read on 2026-12-20, nothing built or run. Revisions: telemetry-sdk main `1443176`, telemetry-ux main `7155ad1`
(the findings were written at `5ac5054`; every UX line cited here is at `7155ad1`), telemetry-qt-client main `41a73af`.
**Read** = seen in the code or counted with grep or a script. **Inferred** = my judgement. **Not established** = could not verify.
Counts come from `grep -w` over `lib`, `examples`, `tests`, `web`, `doc` (UX, SDK) and `app`, `tests` (client), `third-party/` excluded.
Links open the files on GitHub at those revisions. Revision 2 adds: the facets' signatures (3.3), panels without any provider (3.4, 3.7),
Failed against Refused (2.3), where a preserving write lives (1.4), a typed Descriptor-only opening (4), TypeMismatch before and after (1.1).

The owner's client is pinned (SDK `4365eff`, UX `5ac5054`). Read: its `app/` uses the SDK only through `ConnectionSession`
([App.hpp:279](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/App.hpp#L279)); it uses the UX provider from QML and from C++ ([ProjectPresentation.cpp](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/ProjectPresentation.cpp),
[WatchRecording.cpp](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/WatchRecording.cpp), [EndpointSelection.cpp](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/EndpointSelection.cpp)). The client is moved once, last (section 6).

---

## 1. Item 6: one client API

### 1.1 `TypeMismatch`: no client produces it, so removing it changes no status a program sees

- C++ Dynamic sets `ValueStatus::TypeMismatch` in three places, each only after `current()`/`isCurrent()` has passed:
  [DynamicClient.hpp:1045-1058](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L1045-L1058), [read_many/Client.hpp:204-216](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/read_many/Client.hpp#L204-L216),
  [batch/Client.hpp:248](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/batch/Client.hpp#L248).
- `current()` requires the binding's schema owner and generation to equal the client's ([DynamicClient.hpp:503-514](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L503-L514)) and the client's
  schema to be `valid()`, i.e. its workspace still at that generation ([RuntimeSchema.hpp:350-353](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/telemetry/runtime/RuntimeSchema.hpp#L350-L353)).
  A workspace's tables change only through `reset()`, which raises the generation ([RuntimeSchema.hpp:205-212](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/telemetry/runtime/RuntimeSchema.hpp#L205-L212)).
  So once `current()` holds, `contractsMatch()` ([:1026-1039](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L1026-L1039)) cannot fail. The three sites are defensive and
  unreachable within the contract (inferred from the reading; only writing into the workspace's arrays behind its back could reach them).
- No SDK test produces `ValueStatus::TypeMismatch` (grep: 0 in `tests/`). The wrong-operation reply that once gave it (CLIENT_SYMMETRY G2)
  already gives `InvalidPayload` ([DynamicClient.hpp:1050-1055](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L1050-L1055)).

| Situation | C++ Dynamic before -> after | C++ Static | JS Dynamic | JS Static |
| --- | --- | --- | --- | --- |
| binding of an earlier admission or schema (the case TypeMismatch was written for) | `Stale` -> `Stale`: `current()` fails before the check ([:1045-1046](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L1045-L1046), [read_many :204-205](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/read_many/Client.hpp#L204-L205)) | ReadMany `Stale` ([StaticClient.hpp:296-297](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/read_many/StaticClient.hpp#L296-L297)) | `Stale` ([DynamicClient.js:617-619](https://github.com/shpegun60/telemetry-sdk/blob/1443176/web/DynamicClient.js#L617-L619)) | refused `NotAdmitted` ([Client.ts:723-726](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L723-L726)) |
| current binding (contracts then always match) | `Ok`/`NoValue`/`InvalidPayload` -> unchanged | unchanged | unchanged | unchanged |
| the three defensive sites | `TypeMismatch` (never reached) -> `Stale` (never reached) | - | - | - |

Before and after, a program observes the same statuses. What changes is source: code that names `TypeMismatch` stops compiling
([QtConnectionBinding.cpp:28-29](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/QtConnectionBinding.cpp#L28-L29)); the dead `"TypeMismatch"` string tests in
[DynamicBatch.cpp:120](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicBatch.cpp#L120) (also 193, 1745, 1866) and the mappings in
[InspectorModel.hpp:642](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/inspector/InspectorModel.hpp#L642) and [WorkbenchModel.hpp:961](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/workbench/WorkbenchModel.hpp#L961) go.
**Recommended:** one enum of four values (Q1); the alternative, keeping `TypeMismatch` and adding it to JS, freezes a value no client produces.

### 1.2 One `ValueStatus`

| Today | New | Where |
| --- | --- | --- |
| `client::StaticValueStatus {Ok, Stale, NoValue, InvalidPayload}` ([ClientResult.hpp:97-102](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/ClientResult.hpp#L97-L102)) | `client::ValueStatus`, same values | defined once in `ClientResult.hpp` (the `client` component; `uint8_t` as now) |
| `dynamic::ValueStatus` (+`TypeMismatch`) ([DynamicClient.hpp:36-42](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L36-L42)) | `using client::ValueStatus;` in `dynamic` | the same type; `dyn::ValueStatus::Ok` still compiles |
| `read_many::`/`batch::ValueStatus`, the `StaticValueStatus` aliases | `using client::ValueStatus;` | `StaticValueStatus` (83 uses, 13 files) goes |
| JS `ValueStatus` + `BatchValueStatus` ([Client.ts:160-165](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L160-L165)) | `ValueStatus` (already these four) | `BatchValueStatus` (56 uses, 10 files) goes |

### 1.3 One set of operation names (four clients)

| Operation | C++ Static | C++ Dynamic | JS Static | JS Dynamic | New name, all four |
| --- | --- | --- | --- | --- | --- |
| read a Field | `read` | `read` + older `readField` ([:559-589](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L559-L589)) | `read` | `readField` ([:265](https://github.com/shpegun60/telemetry-sdk/blob/1443176/web/DynamicClient.js#L265)) | `read` |
| write a Field | `write` | `write` + older `writeField` | `write` | `writeField` | `write` |
| write over the bytes read before | 1.4 | 1.4 | 1.4 | `writeFieldPreserving` ([:275](https://github.com/shpegun60/telemetry-sdk/blob/1443176/web/DynamicClient.js#L275)) | `writePreserving` (JS Dynamic, see 1.4) |
| run a Command / call a Service | `command` / `service` | same | same | same | unchanged |
| path handle | - | `endpoint(path)` -> `read`/`write`/`call` | - | same | unchanged (`call` dispatches by kind) |
| ReadMany / Batch | `bindReadMany`+`readMany` / `bindBatch`+`batch` | same | `bindReadMany`+`readMany` / `batch(capability, items)` | as JS Static | unchanged (JS binds a Batch per call: a shape, not a name) |
| admit (CLIENT_SYMMETRY N1) | `admit` + older `admitDescriptor` ([DeviceClient.hpp:64-73](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/DeviceClient.hpp#L64-L73)) | `admit` | `openSession(session, header)` ([Client.ts:510](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L510)) | `admit` | `admit(header, session)` (Q2) |
| end the admission | `invalidate` + older `invalidateAdmission` ([:129-136](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/DeviceClient.hpp#L129-L136)) | `invalidate` | `invalidateAdmission` ([:592](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L592)) | `invalidate` | `invalidate` (Q2) |
| evidence the session is over | `confirmQuiescence` + client-level `confirmSessionClosed` ([:113](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/DeviceClient.hpp#L113)) | `confirmQuiescence` | both ([:539](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L539), [:572](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L572)) | `confirmQuiescence` | `confirmQuiescence`; the Backend hook `confirmSessionClosed` stays ([Backend.hpp:61](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/Backend.hpp#L61)) |

Not in this item: `InspectorModel`/`WorkbenchModel` keep `readField(binding, cb)` (Workbench models, not one of the four clients);
JS Static `resetSession()` ([Client.ts:584](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/web/Client.ts#L584)) stays (whether C++ needs a counterpart is not established).
**Deprecated aliases: none (Q3).** Read: the only consumer outside the SDK is UX (paired PR); nothing in the client's `app/`. An alias kept
"for one release" would be in the frozen API, because the freeze follows AC-1h.

### 1.4 Writing over the bytes read before, after the change, and what the clients share

| Client | How a value is written over the bytes read before | Changes? |
| --- | --- | --- |
| JS Dynamic | `writePreserving(endpoint, value, originalPayload, timeoutMs)`: encodes `value` over the exact read payload, keeping F32/F64 NaN bit patterns a JS `Number` loses ([DynamicJsClient.md:81-87](https://github.com/shpegun60/telemetry-sdk/blob/1443176/doc/DynamicJsClient.md#L81-L87), [telemetry.js:1111-1120](https://github.com/shpegun60/telemetry-sdk/blob/1443176/web/telemetry.js#L1111-L1120)) | renamed only |
| C++ Dynamic | `DynamicValueWriter` ([DynamicValueWriter.hpp:76-88](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/telemetry/runtime/DynamicValueWriter.hpp#L76-L88)) edits a copy of the read bytes leaf by leaf; `write(binding, bytes, cb)` sends them. Raw bytes, so nothing is lost | none |
| C++ Static | typed value: read it, change members, `write(endpoint, value, cb)`; a C++ `float`/`double` copy keeps its bits (inferred: the codec writes the value's little-endian bytes) | none |
| JS Static | `write(field, value)` from a typed binding; no preserving write today, none after | none: nothing is lost, and nothing is added (a feature) |

Same names do not mean one implementation. C++ Dynamic is built on the static client's request core: its `Core` is
`client::DeviceClient<BytesOnlyCodec, ...>` with an admission policy that disables typed calls ([DynamicClient.hpp:411](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/dynamic/DynamicClient.hpp#L411),
[DeviceClient.hpp:16-18](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/DeviceClient.hpp#L16-L18)), and the component graph has `dynamic_client` depend on `client`, never the reverse
([Modules.cmake:13](https://github.com/shpegun60/telemetry-sdk/blob/1443176/cmake/Modules.cmake#L13)). An MCU build of the static client links no runtime schema, no `DynamicValueWriter` and no Dynamic code before
or after this change; moving `ValueStatus` into `ClientResult.hpp` adds no dependency to it. JS Dynamic is likewise built over the JS Static
`DeviceClient` ([DynamicClient.js:9](https://github.com/shpegun60/telemetry-sdk/blob/1443176/web/DynamicClient.js#L9)). The renames align what a programmer types, not what is linked.

**Migration.** SDK: `ClientResult.hpp`, `DeviceClient.hpp`, `read_many/{Client,StaticClient,Watch}.hpp`, `batch/{Client,StaticClient}.hpp`, `DynamicClient.hpp`,
the two model headers above, `Client.ts` (+ emitted `.js`/`.d.ts`), `DynamicClient.js`/`.d.ts`, docs, examples; the old names appear in about 60 files, most of them tests
(`readField(`'s 150 uses include the Workbench's own, so the Dynamic client's share is not established). UX paired PR: QtConnectionBinding.cpp, DynamicBatch.cpp,
[web/Provider.js:269-273](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/web/Provider.js#L269-L273), `tests/web_configurator/Provider.mjs` (4), `tests/web_type_names/Page.mjs:26`. Client: none until its pin moves.
**Risk:** low; `ClientResult.hpp` is on the MCU path, so the Cortex-M7 job runs locally. **PRs:** SDK-1 with UX-1 paired, before S-10 and S-11.

---

## 2. Item 10: names in UX before the freeze

### 2.1 The rules (one per idea)

- **R1 Why it failed.** A sentence saying why something cannot be done, or why it failed, is `problem` (empty when none); a qualified one is
  `<thing>Problem`. `error` names only a severity (`Theme.error`, the Log's `errorCount`). In result maps the key is `problem`.
- **R2 How something asked ended.** One enum, `Telemetry.Outcome` ([Status.hpp:34-40](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/core/Telemetry/UX/Status.hpp#L34-L40)), gains `Differs`, appended so the others keep
  their numbers: `None, Done, Accepted, Refused, Unknown, Differs`. `Unknown`: it was sent or ran and what it did is not known; it is never a refusal.
  `Refused`: not done, and known not done (refused here, never sent, or refused by the device). A property holding it is `outcome`, or `<op>Outcome`
  where an object does several operations; its sentence is the same name + `Text`; when it came, + `At`. "On its way" is a boolean (`writing`, `busy`).
- **R3 How often.** A QML property that says how often something is done is `interval` or `<thing>Interval`, in milliseconds, no unit in the name,
  as Qt's `Timer.interval` and the elements' `interval` ([TelemetryField.hpp:39](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/TelemetryField.hpp#L39)). Every other time keeps its unit: spans and ages
  (`spanSeconds`, `previewAgeMs`, `lastReadMs`), moments (`cursorUtcMs`, `writtenAt`), map keys (`achievedPeriodMs`), C++ parameters and structs (`timeoutMs`).
- Scope: the UX library. The SDK's `ConnectionSession::lastError` and the client's own seven `error` properties: Q5.

### 2.2 Rename table

| C++ (class::member) | QML today -> new | Declared | Uses in UX (lib, examples) | Uses in the client |
| --- | --- | --- | --- | --- |
| `CapabilityContent`, `DescriptorContent`, `JsonContent`, `ModbusMapContent`, `ValuesContent` `::error()` | `error` -> `problem` | [CapabilityContent.hpp:29](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/CapabilityContent.hpp#L29), [DescriptorContent.hpp:83](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DescriptorContent.hpp#L83), [JsonContent.hpp:69](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/JsonContent.hpp#L69), [ModbusMapContent.hpp:29](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/ModbusMapContent.hpp#L29), [ValuesContent.hpp:112](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/ValuesContent.hpp#L112) | C++ [TelemetryCodecs.cpp:91](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/TelemetryCodecs.cpp#L91), 139, 158, 191; [JsonContent.cpp:591](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/JsonContent.cpp#L591); QML none | none |
| `DeviceFilesModel::error()` | `error` -> `problem` | [DeviceFilesModel.hpp:30](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DeviceFilesModel.hpp#L30) | [DeviceFilesPanel.qml:500](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DeviceFilesPanel.qml#L500), 509, 533 | none |
| `FileContent::error()`, `::codecError()` | -> `problem`, `codecProblem` | [FileContent.hpp:155](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/FileContent.hpp#L155), 170 | [FileViewer.qml:80](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/FileViewer.qml#L80), 82, 566 | none |
| `QtConnectionBinding::lastError()` | -> `problem` | [QtConnectionBinding.hpp:19](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/QtConnectionBinding.hpp#L19) | none found | none |
| `::presentationError()` (provider, binding) | -> `presentationProblem` | [provider .hpp:263](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L263), [QtConnectionBinding.hpp:20](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/QtConnectionBinding.hpp#L20) | [examples/qt_connection/main.cpp:34](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/examples/qt_connection/main.cpp#L34) | none |
| `RecordingHistory::error()`, `HistoryReader::error()` (C++) | -> `problem()` | [RecordingHistory.hpp:158](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/recording/Telemetry/Recording/RecordingHistory.hpp#L158), 207 | [RecordedTraces.cpp:384](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/Recording/RecordedTraces.cpp#L384), 1330; [RecordingHistory.cpp:913](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/recording/Telemetry/Recording/RecordingHistory.cpp#L913) | none |
| map key `error` of `exportModbusMap`, `watchEditPreview` | -> `problem` | provider .hpp 492-496, 532-535 | [ModbusExportDialog.qml:48](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/ModbusExportDialog.qml#L48), [WatchlistPanel.qml:3643](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L3643), [ValueCell.qml:157](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/ValueCell.qml#L157), 323 | none |
| `TelemetryField::writeProblem()` | -> `writeOutcomeText` (R2) | [TelemetryField.hpp:70](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/TelemetryField.hpp#L70) | [examples/qt_device/Main.qml:72](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/examples/qt_device/Main.qml#L72); lib 16, tests 22, `doc/QmlElements.md` 1 | none |
| provider `writeOutcome`, `commandOutcome`, `serviceOutcome` (sentences), `*NeedsAttention` | -> `FieldActions.outcomeText`, `CallActions.commandOutcomeText`/`serviceOutcomeText`, `...OutcomeNeedsAttention` | [provider .hpp:249-254](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L249-L254) | [EndpointPanel.qml:211-214](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointPanel.qml#L211-L214), 234-236 | none |
| provider `watchWriteKind` (string), `watchWriteOutcome`, `watchWriteAt` | -> `WatchValues.writeOutcome` (Outcome; "writing" and "" are `None`, with `writing`), `writeOutcomeText`, `writeOutcomeAt` | [provider .hpp:188-196](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L188-L196) | [WatchlistPanel.qml:51](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L51), 53, 54, 60, 2362 | C++ tests 2x `watchWriteOutcome()`: unchanged (3.6) |
| row role `writeState` (pending, confirmed, differs, unconfirmed) | -> role `writeOutcome` (Outcome) + role `writing` (bool) | [WatchlistModel.cpp:1203](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/values/Telemetry/UX/WatchlistModel.cpp#L1203), [WatchRows.cpp:26](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchRows.cpp#L26) | [WatchlistPanel.qml:2990-3009](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L2990-L3009); provider .cpp 1624-1647, 5624, 5722 | none |
| Log map `result` (pending, ok, doubt, refused, failed) | -> Outcome, table 2.3 | [provider .hpp:668-683](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L668-L683) | [EventLog.cpp:69-73](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EventLog.cpp#L69-L73), 139 | passes the map on ([Main.qml:706](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/Main.qml#L706)) |
| provider `watchIntervalMs`, `watchIntervalMinimumMs` | -> `WatchValues.interval`, `intervalMinimum` | [provider .hpp:200](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L200), 206 | [WatchlistPanel.qml:400](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L400), 1529-1530, 1534, 1543, 1644, 1666, 1698, 1709 | [PollingChip.qml:26-27](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/PollingChip.qml#L26-L27), [StatusBar.qml:74](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/StatusBar.qml#L74), 79, 83; C++ [ProjectPresentation.cpp:144](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/ProjectPresentation.cpp#L144), 249, 437, 462 unchanged (3.6) |
| provider `previewIntervalMs` | -> `TreePreviews.interval` | [provider .hpp:120](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L120) | [EndpointTreePanel.qml:394-397](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointTreePanel.qml#L394-L397) | none |
| `EndpointTreePanel.previewIntervalMs` | -> `previewInterval` | [EndpointTreePanel.qml:381](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointTreePanel.qml#L381) | same file 388, 390, 394, 396, 2108, 2115 | [Main.qml:1040](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/Main.qml#L1040), 1155 (saved key `intervalMs` stays: data) |
| `DeviceFileLive::periodMs` | -> `interval` | [DeviceFileLive.hpp:42](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DeviceFileLive.hpp#L42) | [ValuesView.qml:393-394](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/ValuesView.qml#L393-L394); `FileContent.hpp:311` (comment) | none |

Kept (they follow the rules): `problem` on the seven elements, `TelemetryField.writeOutcome`, `TelemetryCall.outcome`/`outcomeText`, `interval`, `fieldInterval`,
`reconnectInterval`, `EventLog.errorCount`, `checkWatchPath`'s status word `"error"` (a status, not a sentence). UX tests: `device_files/main.cpp` calls `error()` 9 times;
the other test uses are counted per name above, not listed line by line.

### 2.3 The Log's `failed` and `Refused`: merged only because they mean the same (Q4 settled by the reading)

Read: the Log's kinds come from `unsuccessfulKind` ([provider .cpp:338-346](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.cpp#L338-L346)): client status `Ok` with a device refusal
-> `refused`; `OutcomeUnknown` -> `doubt`; any other status -> `failed`. The Log gives `refused` and `failed` the same severity
([EventLog.cpp:69-73](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EventLog.cpp#L69-L73)); the Watchlist already shows that very `failed` as `refused` ([provider .cpp:1650-1660](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.cpp#L1650-L1660)).
Which statuses can reach `failed` is decided in the SDK's backends: a request that changes the device (a write, a Command, a Service, a Batch with one)
lost after its handoff to the transport completes as `OutcomeUnknown`, whatever the cause - timeout, session lost, malformed reply
([encoded/Backend.hpp:366-373](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/encoded/Backend.hpp#L366-L373), [rpc/Backend.hpp:287-294](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/rpc/Backend.hpp#L287-L294), the only producer of
`TransportError`). The rule "unknown after sending is never a refusal" therefore already holds at the source; the mapping keeps it:

| Case | Client status (read) | Log today | Watchlist today | Outcome |
| --- | --- | --- | --- | --- |
| refused here before submitting: changes off, not writable, out of range, larger than one write | none sent; `ReadOnly`, `PayloadFull`, `BufferTooSmall`, `InvalidArgument` | `refused` | `refused` | `Refused` |
| never handed off: queue full, not admitted, closed, cancelled or timed out while queued, busy, recovery required, ids exhausted, unsupported, request codec | the other statuses, from the queue ([DeviceClient.hpp:394-417](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/client/DeviceClient.hpp#L394-L417)) | `failed` | `refused` | `Refused` (known not done) |
| sent, the device refused | `Ok`, dispatch or endpoint status not 0 | `refused` | `refused` | `Refused` |
| sent or running, then lost: timeout, session lost, transport broke, malformed reply | `OutcomeUnknown` (backends above) | `doubt` | `unconfirmed` | `Unknown` |
| written, the confirming read failed | write `Ok`, read failed | `doubt` | `unconfirmed` | `Unknown` |
| written, read back another value | write `Ok`, read `Ok` | `doubt` ([:1625](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.cpp#L1625)) | `differs` | `Differs` |
| a Command the device took, not finished | `Ok`, endpoint status 1 | `ok` | - | `Accepted` |
| done and confirmed | `Ok` | `ok` | `confirmed` | `Done` |

Residual risk: a backend written later that completes a mutating request lost after handoff with a status other than `OutcomeUnknown` would be
shown `Refused`. Guard: the SDK's backend contract states the rule (it does, in both backends' comments), and UX-3b adds one check per side
(a write lost after handoff is `Unknown`; one refused in the queue is `Refused`) next to `tests/qt_connection/Drops.cpp`. Not established: when the
Details path's `writeCompleted` is false with a default `Ok` status ([:1747-1760](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.cpp#L1747-L1760)); UX-3b checks it first.

**Migration (section 2).** UX only, about 25 lib/example files; tests follow in each PR. Client: two lines of `Main.qml`; the provider rows reach it
through section 3. **Risk:** medium (QML names fail at run time): every PR runs the UX suites and qmllint over `lib/qml`. **PRs:** UX-3a (R1),
UX-3b (R2, table 2.3), UX-3c (R3 outside the provider). The provider's own rows land with its facets (UX-4x), so no name changes twice.

---

## 3. Item 13: typed provider contracts, split by capability

### 3.1 The shape

- **A facet** is an abstract C++ `QObject` in `configurator` (Qt only, no SDK), registered `QML_ELEMENT` + `QML_UNCREATABLE` in `Telemetry.UX`, so a QML
  property can be typed with it and qmllint checks each member. Pure virtual members are the minimum a backend implements; the rest have defaults
  meaning "not offered". Optional abilities of one facet are sub-facets reached from it (`watch.formats`), null when not offered.
- **A panel takes its facets directly.** Each panel has one typed, settable property per facet it reads. `provider` (a `PanelProvider`) is an optional
  convenience that only supplies their default bindings: `property WatchValues watch: provider ? provider.watch : null`. A host sets either.
  Nothing requires a `PanelProvider`, a `TelemetrySession` or the Telemetry protocol (3.4, 3.7). The facet properties are not `required` because they
  default from `provider`; a panel whose main facet is null shows its empty state. `required property` serves the delegates' model roles (the
  135 `typeof model.X` guards, Q-17), changed in the same PRs.
- Why not one QObject implementing several interfaces: a `QML_INTERFACE` is not a QObject (no properties or signals to bind) and is anonymous in QML,
  so no `.qml` file can type a property with it ([qqmlintegration.h](https://doc.qt.io/qt-6/qqmlintegration-h.html#QML_INTERFACE)).
  Not established: that an abstract class registers with `QML_UNCREATABLE` in Qt 6.12; UX-4a proves it first (build, qmllint, a typed panel property).

### 3.2 Overview

Today 12 panel files call 120 distinct provider members 496 times, 103 of them behind a `typeof` probe (read, by a script over `lib/qml`).

| Facet | Reached as | Capability | Panels | Provided today by |
| --- | --- | --- | --- | --- |
| `PanelFacet` | base of all | connection, busy, changes allowed, undo history | all | provider `connected`, `busy`, `allowMutations`, `history` |
| `PanelProvider` | the host's object | nullable getters of the facets below | optional | `DynamicConfiguratorProvider` derives from it |
| `DeviceTree` | `provider.tree` | the endpoints, the selection, reveal a group | EndpointTreePanel; EndpointPanel | same-named members |
| `TreePreviews` | `tree.previews` | values shown in the tree's rows | EndpointTreePanel | `preview*` members |
| `EndpointDetails` | `provider.details`, `batch.item` | the selected endpoint's values, request, response | EndpointPanel and its wrappers | the provider and **`BatchItemDetails` already** ([provider .hpp:25-105](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/DynamicConfiguratorProvider.hpp#L25-L105)) |
| `FieldActions` | `details.fieldActions` | values read and write (the selection) | EndpointPanel | `refresh`, `apply`, `writeOutcome*` |
| `CallActions` | `details.calls` | Commands and Services | EndpointPanel | `executeCommand`, `callService`, `*Outcome` |
| `WatchValues` | `provider.watch` | values read and write (many, polled) | WatchlistPanel, WatchAddRow, TrendPanel; tree boxes | `watch*` members |
| `WatchFormats`, `WatchLimits`, `WatchSets` | `watch.formats`, `.limits`, `.sets` | number formats; limits and ranges; parameter sets | WatchlistPanel | `watchFormat*`, `watchLimits*`, `watchSet*` |
| `ValueDeclarations` | `provider.declarations` | unit, range, step, default as declared | WatchlistPanel, EndpointTreePanel, EndpointPanel | `valueProperties` |
| `PlotFeed` | `provider.plot` | plot data (a `WatchTraces`) and "+ Value" | TracePlot, PlotAddChip | `watchTraces`, `checkPlotPath`, `plotPaths` |
| `BatchList` | `provider.batch` | the Batch | BatchPanel, BatchAddRow; Watchlist, tree | `batch*` members |
| `TreeDrops` | `provider.drops` | a drag from the Device tree onto a panel | tree, Watchlist, Plot, Batch | `dropPlan`, `dropOn` |
| `ModbusMap` | `provider.modbusMap` | the selection's Modbus line, export | ModbusExportDialog, EndpointPanel, tree; client AppMenuBar | the provider and **`ModbusMapFile` already** (passed in the provider's place, [Main.qml:336](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/Main.qml#L336)); settles U-8 |

### 3.3 Signatures

Notation, to keep the sketches short: `P(T name)` is `Q_PROPERTY(T name READ name NOTIFY changed)` with `virtual T name() const`; `PW(T name)` adds
`WRITE setName` and `virtual void setName(T)`; `PC(T* name)` is `Q_PROPERTY(T* name READ name CONSTANT)`, default `nullptr`; `I(...)` is a
`Q_INVOKABLE virtual` function. `= 0` is pure virtual (the minimum); `-> x` is the default and what it means. Every facet class carries
`Q_OBJECT QML_ELEMENT QML_UNCREATABLE("A backend provides it.")` and lives in `namespace telemetry::ux`. Map results use the provider's shapes
(`{status: "ok" | "refused" | ..., message}`); a default refusal is `{status: "refused", message: ""}`.

```cpp
class PanelFacet : public QObject {                    // base of every facet; PathAddRow types its `facet` with it
    P(bool connected)                  -> true          // the source is there
    P(bool busy)                       -> false         // an operation of this source is in flight
    PW(bool allowMutations)            -> false; set ignored   // changes off: the panels refuse writes and say so
    P(telemetry::ux::UndoHistory* history) -> nullptr   // nothing is recorded as a step
  signals: void changed();
};
class PanelProvider : public QObject {                 // optional: what a host hands a panel as `provider`
    PC(DeviceTree* tree)  PC(EndpointDetails* details)  PC(WatchValues* watch)  PC(PlotFeed* plot)
    PC(BatchList* batch)  PC(TreeDrops* drops)  PC(ModbusMap* modbusMap)  PC(ValueDeclarations* declarations)
    P(QString statusText)              -> ""            // "what just happened", one line
  signals: void changed();
};
class DeviceTree : public PanelFacet {
    P(QAbstractItemModel* endpoints)   = 0              // roles and invokables (pathOf, isGroup, ...): EndpointModel's; listed in UX-4b (not established here)
    P(QModelIndex selectedEndpointIndex) -> invalid
    PC(TreePreviews* previews)                          // null: no values in the rows
    I(bool selectEndpoint(const QModelIndex& index))  -> false
    I(void revealGroup(const QString& path))          -> emits revealGroupRequested(path)
  signals: void revealGroupRequested(const QString& path);
};
class TreePreviews : public PanelFacet {
    P(bool supported) -> true;   PW(int interval) = 0;   I(void readNow()) = 0;
    I(bool setDemand(QObject* view, const QVariantList& indexes)) = 0;   I(void clearDemand(QObject* view)) = 0;
};
class EndpointDetails : public PanelFacet {
    P(QString selection) = 0;  P(QAbstractItemModel* values) = 0;  P(QAbstractItemModel* responses) = 0;
    P(bool commandSelected) = 0;  P(bool serviceSelected) = 0;
    P(QVariantMap selectionInfo)       -> {}            // the panel composes line 2 itself
    P(QAbstractItemModel* definitions) -> nullptr;  P(QModelIndex definitionRootIndex) -> invalid
    P(QString serviceResponseEndpoint) -> "";  P(bool editing) -> false;  P(bool canEdit) -> false (shown, not edited)
    P(QVariantMap status)              -> {}            // was detailsStatus; the panel composes it from the outcomes
    P(QString valueNote) -> "";  P(bool switchable) -> false   // Read | Write switch of a Batch item
    PC(FieldActions* fieldActions)  PC(CallActions* calls)  // null: no Read/Apply, no Execute/Call
    I(bool setScalarText(const QModelIndex& index, const QString& text)) -> false;  I(void closeValue()) -> nothing
    I(bool setOperation(const QString& operation)) -> false
    I(QVariantMap defaultsUnder(const QString& row) const) -> {declared: 0, differing: 0};  I(int resetDefaultsUnder(const QString& row)) -> 0
    I(QString path(const QString& row) const) -> row;  I(QVariantMap replyProperties(const QString& row) const) -> {declared: false}
  signals: void readFinished(bool published);
};
class FieldActions : public PanelFacet {
    P(bool canRefresh) = 0;  I(bool refresh()) = 0;     // read the selection
    P(bool canApply) -> false;  I(bool apply()) -> false;  I(bool beginEdit()) -> false;  I(void cancelEdit()) -> nothing
    P(bool selectionRequiresDiscard) -> false;  P(QString outcomeText) -> "";  P(bool outcomeNeedsAttention) -> false
  signals: void applyFinished(bool confirmed);
};
class CallActions : public PanelFacet {
    P(bool canExecute) = 0;  I(bool executeCommand()) = 0;  P(bool canCallService) = 0;  I(bool callService()) = 0;
    P(QString commandOutcomeText) -> "";  P(QString serviceOutcomeText) -> "";
    P(bool commandOutcomeNeedsAttention) -> false;  P(bool serviceOutcomeNeedsAttention) -> false;
  signals: void commandFinished(bool executed, bool accepted);  void serviceFinished(bool succeeded, bool published);
};
class WatchValues : public PanelFacet {
    P(QAbstractItemModel* rows) = 0;  P(bool active) = 0;  PW(int interval) = 0;  I(void start()) = 0;  I(void stop()) = 0;
    P(QObject* shown)                  -> a WatchRows over rows(), made by the base   // the list or tree the panel draws
    P(int count) -> rows()->rowCount();  P(int limit) -> INT_MAX;  P(bool readable) -> count() > 0
    P(bool pending) -> false;  P(QString status) -> "";  P(QVariantMap pace) -> {} (no pace line);  P(int intervalMinimum) -> 1
    PW(bool individual) -> false;  P(bool requiresExplicitIndividual) -> false;  P(bool readManySupported) -> false
    PW(bool pushAllowed) -> false;  P(bool pushOffered) -> false;  P(bool changesWhilePolling) -> true;  P(int revision) -> 0
    I(void refresh()) -> nothing;  P(bool canAdd) -> false;  I(bool addSelection()) -> false   // was addWatch
    I(QVariantMap checkPath(const QString& text) const) -> refused;  I(QVariantMap addPaths(const QStringList& lines)) -> refused
    I(QVariantMap removeRows(const QVariantList& rows)) -> refused;  I(void clear()) -> nothing   // removeWatch(row) folds into removeRows
    I(QStringList paths() const) -> the rows' `name`;  I(int rowOf(const QString& path) const) -> the row whose `name` is path, else -1
    // writing a row
    P(bool canWrite) -> false;  P(bool writing) -> false;  I(bool write(int row, const QString& text)) -> false
    I(bool hold(int row, const QString& text, const QString& reason)) -> false;  I(bool dropHeld(int row)) -> false
    P(telemetry::ux::states::Outcome writeOutcome) -> None;  P(QString writeOutcomeText) -> "";  P(double writeOutcomeAt) -> 0
    I(QVariantMap editPreview(int row, const QString& text) const) -> {};  I(QString editStep(int row, const QString& text, int direction) const) -> ""
    I(QString rangeRefusal(int row, const QString& text) const) -> ""
    // the Device tree's watch boxes, over indexes of DeviceTree.endpoints: default, no box
    I(int treeState(const QModelIndex& index) const) -> -1;  I(QString treeRefusal(const QModelIndex& index) const) -> ""
    I(QVariantMap treeTally(const QModelIndex& index) const) -> {};  I(bool treeCandidate(const QModelIndex& index) const) -> false
    I(QVariantMap setTreeWatched(const QVariantList& indexes, bool watched)) -> refused;  I(QVariantMap addTreeRows(const QVariantList& indexes)) -> refused
    PC(WatchFormats* formats)  PC(WatchLimits* limits)  PC(WatchSets* sets)
  signals: void writeFinished(bool confirmed);
};
class WatchFormats : public PanelFacet {               // all pure: a backend that offers formats offers all of this
    P(QString format) = 0;  P(int ownCount) = 0;  I(bool choose(const QString& format)) = 0;
    I(bool setRowFormat(const QVariantList& rows, const QString& format)) = 0;  I(QVariantMap reset()) = 0;  I(bool differ() const) = 0;
};
class WatchLimits : public PanelFacet {
    P(QVariantMap limits) = 0;  P(QStringList rangeBeyond) = 0;
    I(QVariantMap setLimits(const QVariantList& rows, const QVariant& low, const QVariant& high)) = 0;
    I(QStringList defaultLines(const QVariantList& rows) const) -> []      // no defaults declared
};
class WatchSets : public PanelFacet {
    P(QVariantMap set) = 0;  P(QString name) = 0;  I(QVariantMap save(const QUrl& file, const QVariantList& rows = {})) = 0;
    I(QVariantMap load(const QUrl& file)) = 0;  I(void clear()) = 0;  I(QVariantMap entry(int row) const) = 0;  I(QStringList missing() const) = 0;
};
class ValueDeclarations : public PanelFacet {
    I(QVariantMap properties(const QString& path) const) = 0;  // {path, unit, range, step, defaultWords, declared}
};
class PlotFeed : public PanelFacet {
    P(telemetry::ux::WatchTraces* traces) = 0;           // the data the Plot draws (3.7)
    P(bool canAdd) -> false;  I(QVariantMap checkPath(const QString& text) const) -> refused;  I(QVariantMap addPaths(const QStringList& lines)) -> refused
};
class BatchList : public PanelFacet {
    P(QAbstractItemModel* items) = 0;  P(int count) = 0;  P(int selection) = 0;  P(bool pending) = 0;  P(bool canExecute) = 0;
    I(bool select(int row)) = 0;  I(bool execute()) = 0;
    P(EndpointDetails* item) -> nullptr (no Details pane);  P(bool supported) -> true;  P(QString status) -> "";  P(bool attention) -> false
    P(QVariantMap kinds) -> {};  P(QVariantMap limits) -> {};  P(QVariantList transfers) -> [];  P(int resumeFrom) -> 0
    I(bool canExecuteFrom(int row) const) -> false;  I(bool executeFrom(int row)) -> false;  I(bool remove(int row)) -> false
    I(bool move(int row, int delta)) -> false;  I(bool moveTo(int row, int to)) -> false;  I(bool clear()) -> false
    I(QVariantMap duplicate(int row)) -> refused;  I(QVariantMap checkDuplicate(int row) const) -> refused
    I(QVariantMap checkPath(const QString& text) const) -> refused;  I(QVariantMap addPaths(const QStringList& lines)) -> refused
    I(int itemCount(const QStringList& lines) const) -> 0;  I(QVariantMap removeItems(const QVariantList& uids, const QString& words = {})) -> refused
    I(QStringList lines() const) -> []
  signals: void finished();
};
class TreeDrops : public PanelFacet {
    I(QVariantMap plan(const QVariantList& items, const QString& target) const) = 0;  // target: "watchlist", "plot", "batch"
    I(QVariantMap drop(const QVariantList& items, const QString& target)) = 0;
};
class ModbusMap : public PanelFacet {
    P(QString state) = 0;                                // "absent", "reading", "known", "unreadable"
    P(QString problem) -> "";  P(QString summary) -> "";  I(QString line(const QString& path) const) -> ""
    I(int values(const QString& scope) const) = 0;  I(QString exportName(const QString& format) const) = 0;
    I(QVariantMap exportTo(const QString& scope, const QUrl& file, const QString& format) const) = 0;
};
```

### 3.4 Each panel's facets: all settable, `provider` optional

| Panel | Facet properties (each defaults from `provider`) | Needed for its main view | Optional, and what it adds |
| --- | --- | --- | --- |
| EndpointTreePanel | `tree`, `watch`, `drops`, `batch`, `modbusMap`, `declarations` | `tree` | `tree.previews` values in rows; `watch` boxes and "Add to Watchlist"; `drops` drags; `batch` "Keep only the reads"; `modbusMap` its count; `declarations` properties |
| EndpointPanel (FieldEditor, CommandPanel, ServicePanel take the same) | `details`, `tree`, `modbusMap`, `declarations` | `details` | `details.fieldActions` Read/Apply; `details.calls` Execute/Call; `tree` reveals the breadcrumb's group (without it only `groupRevealRequested` is emitted); `modbusMap` line; `declarations` |
| Configurator | `details`, `tree`, `watch`, `batch` | `details`, `tree` | the rest as above |
| WatchlistPanel | `watch`, `drops`, `batch`, `declarations`, `plot` | `watch` | `watch.formats`/`.limits`/`.sets` menus; `drops`; `batch` "Add to Batch"; `declarations` properties; `plot` its traces for "Plot" |
| WatchAddRow / TrendPanel | `watch` | `watch` | - |
| TracePlot | `traces` (`WatchTraces`), `plot`, `watch`, `drops` | `traces`, or `plot` (whose `traces` it then takes) | `plot.canAdd` "+ Value"; `watch` "Add to Watchlist"; `drops` |
| PlotAddChip | `plot` | `plot` | - |
| BatchPanel / BatchAddRow | `batch`, `drops` | `batch` | `batch.item` the Details pane; `drops` |
| ModbusExportDialog | `modbusMap` | `modbusMap` | - |
| PathAddRow | `facet` (a `PanelFacet`, for "Allow changes") | - | - |

`TracePlot { traces: x }` stays as `TelemetryPlot` and the history plot use it today; `TracePlot { plot: powerAnalyzer.plotData }` and
`WatchlistPanel { watch: powerAnalyzer.watch }` need nothing else (3.7).

### 3.5 How `DynamicConfiguratorProvider` provides them

Each facet is a small adapter the provider owns, as `BatchItemDetails` is today: every member forwards to the provider's existing method of the same
meaning, and the adapter's `changed()` is the provider's `stateChanged()` (or `modbusMapChanged()`) passed on. No logic moves; the 6,700-line `.cpp`
is not rewritten (estimate: about 15 adapters of 40-80 lines). Behaviour is unchanged, including one notification for 81 properties; a facet's own
`changed()` is where U-14 can split it later without an API change. `BatchItemDetails` derives from `EndpointDetails`, `ModbusMapFile` from `ModbusMap`.

### 3.6 What is deliberately in no facet

- **The host's API stays on the concrete class**: `setBinding`, `deviceName`, `setHistory`, `setPresentation`/`presentationProblem`, project persistence
  (`watchBindings`, `addWatchBindings`, `restoreWatchBindings`, `watchRowFormats`/`setWatchRowFormats`, `restoreWatchLimits`, `setWatchFormat` without a step),
  the recording feed (`watchCompleted`, `plotReadCompleted`, `plotReads`, `plotReadCount`, `polls`, `watchWriteEndedNs`) and the Log (`operationOutcome`).
- **Its C++ methods stay public** (Q6). Read: UX tests call provider methods 1,336 times, client tests 676, the client's `app/` about 100. Only their QML
  markers (`Q_PROPERTY`, `Q_INVOKABLE`) go for members a facet carries, so QML has one name per idea; C++ keeps the concrete class's names.
- Connection and discovery (`ConnectionSession`, `TelemetrySession`). The browser's provider ([web/ProviderContract.js](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/web/ProviderContract.js)), separate by design.
- Files: `DeviceFilesPanel` is typed to `DeviceFilesModel` and `DeviceFileTransfers` (SDK-bound, no second backend); an abstract base later keeps every host that passes them working (Q11).
- `PathCompletionSource` stays a C++ interface (`PathCompletion` casts its source); the facet behind a "+" row implements it.
- The models' role sets are documented per facet, not typed (QML has no typed roles). QML-creatable facets (a backend in QML alone): not now (Q7).

### 3.7 Two backends of someone's own, with no provider, session or protocol

**A Plot of the program's own samples.** The contract the Plot draws from is `WatchTraces`: a concrete, Qt-only class
([WatchTraces.hpp:42-45](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchTraces.hpp#L42-L45)) that `TraceView` reads directly ([TraceView.cpp:191](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/TraceView.cpp#L191)); `PlotFeed` is the facet
around it that adds "+ Value". Concrete is right here: it is a data store (rings, cap, ten minutes, curves, colours), not behaviour a backend varies,
and its constructor is public in C++ (`QML_UNCREATABLE` only stops QML). Its live feed is `setPaths(membership, {series -> path})` then
`append(const WatchFrame&)` ([WatchTraces.hpp:93](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchTraces.hpp#L93), [:134](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchTraces.hpp#L134)), with the live rules (ten minutes, 65,536 readings
a value). `setRecorded`/`appendRecorded` ([:187-191](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchTraces.hpp#L187-L191)) are for a recording: no window and no cap, so a live feed through them grows
without bound. `WatchFrame` ([WatchFrame.hpp:66-98](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/core/Telemetry/UX/WatchFrame.hpp#L66-L98), core, Qt only) is shaped by the protocol: a series is `id | leaf << 32`, and a
reading counts only when the frame is `Current` and its native, item and value statuses are 0, while two of them default to -1
([WatchTraces.cpp:27-32](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchTraces.cpp#L27-L32)). It works today without the protocol, as below, but it is easy to get wrong; a plain
`append(path, TraceReading)` with the live rules would be the convenient door (Q12).

```cpp
// powerAnalyzer's own measurements on the live Plot.
class AnalyzerPlot final : public telemetry::ux::PlotFeed {
	Q_OBJECT
public:
	AnalyzerPlot()
	{
		traces_.setPaths(1, {{1, QStringLiteral("analyzer/U1")}, {2, QStringLiteral("analyzer/I1")}});
		traces_.setUnit(QStringLiteral("analyzer/U1"), QStringLiteral("V"));
		traces_.plotMany({QStringLiteral("analyzer/U1"), QStringLiteral("analyzer/I1")});
	}
	telemetry::ux::WatchTraces* traces() const override { return &traces_; }
	void add(double u1, double i1)                   // called by the program for each new pair of samples
	{
		using namespace telemetry::ux;
		WatchFrame frame;
		frame.phase = WatchCompletionPhase::Current;
		frame.native.value = 0;                          // -1 by default: "no reading"
		frame.completed = {WatchTraces::nowNs(), QDateTime::currentMSecsSinceEpoch()};
		frame.count = 2;
		const double values[] = {u1, i1};
		for (std::size_t i = 0; i < 2; ++i) {
			auto& row = frame.rows[i];
			row.id = quint32(i + 1);                     // the series given to setPaths
			row.itemStatus = row.valueStatus = 0;        // -1 by default
			row.value.type = {0, WatchScalar::F64, 8, false};
			row.value.assign(reinterpret_cast<const std::byte*>(&values[i]), 8);   // little-endian host
		}
		traces_.append(frame);
	}
private:
	mutable telemetry::ux::WatchTraces traces_;
};
```
```qml
TracePlot { anchors.fill: parent; plot: powerAnalyzer.plotData }   // or: traces: powerAnalyzer.plotData.traces
```
It draws both curves with the cursor, Measure, lanes and limits; no "+ Value" (`canAdd` false), no drops, no "Add to Watchlist".

**A Watchlist over the program's own poller.** Rows: any `QAbstractItemModel`; `WatchRows` finds its roles by name and reads a missing one as nothing
([WatchRows.hpp:23-25](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchRows.hpp#L23-L25), [WatchRows.cpp:21-27](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchRows.cpp#L21-L27)). Required by the row delegate: `name` (the value's path: it names the row and
groups the tree view), `status` (`"Ok"` for a reading; `"Pending"`, `"Not read"`, `"Stale"`, `"ReadError"` or `"Failed: <why>"`, any other word shown as it is,
[WatchlistPanel.qml:896-915](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L896-L915)) and `text` (the value as text) ([:2815-2822](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L2815-L2822)). Optional: `typeText`, `unit`, `access`,
`watchKey` (the tree's order), and for writes `writable`, `editorText`, `editorKind`, `writeRefusal` with the WL-9 roles.

```cpp
class PollerWatch final : public telemetry::ux::WatchValues {
	Q_OBJECT
public:
	enum Role { Name = Qt::UserRole + 1, Text, Status, TypeText, Unit };
	explicit PollerWatch(Poller& poller) : poller_(poller)
	{
		rows_.setItemRoleNames({{Name, "name"}, {Text, "text"}, {Status, "status"}, {TypeText, "typeText"}, {Unit, "unit"}});
		for (const auto& value : poller_.values()) {     // the program's own list: path, unit
			auto* item = new QStandardItem;
			item->setData(value.path, Name);
			item->setData(QStringLiteral("Not read"), Status);
			item->setData(QStringLiteral("f32"), TypeText);
			item->setData(value.unit, Unit);
			rows_.appendRow(item);
		}
		timer_.setInterval(1000);
		timer_.callOnTimeout(this, &PollerWatch::poll);
	}
	QAbstractItemModel* rows() const override { return &rows_; }
	bool active() const override { return timer_.isActive(); }
	int interval() const override { return timer_.interval(); }
	void setInterval(int ms) override { timer_.setInterval(ms); Q_EMIT changed(); }
	void start() override { timer_.start(); Q_EMIT changed(); }
	void stop() override { timer_.stop(); Q_EMIT changed(); }
private:
	void poll()
	{
		for (int row = 0; row < rows_.rowCount(); ++row) {
			const std::optional<float> reading = poller_.read(row);   // the program's own Modbus read
			rows_.item(row)->setData(reading ? QString::number(*reading) : QString{}, Text);
			rows_.item(row)->setData(reading ? QStringLiteral("Ok") : QStringLiteral("ReadError"), Status);
		}
	}
	Poller& poller_;
	mutable QStandardItemModel rows_;
	QTimer timer_;
};
```
```qml
WatchlistPanel { anchors.fill: parent; watch: powerAnalyzer.watch }
```
It shows the rows as a list or a tree, Start and Stop, and the interval; no write box (`canWrite` false), no format, limits or sets menus
(null sub-facets), no drops. The test fakes take the same path.

### 3.8 Migration, risk, PRs

**UX:** 12 panel files and 4 wrappers (496 uses move to facets; the 103 probes go, most replaced by a null check of a sub-facet); 7 example QML files
(20 uses); the 9 QML fakes of `tests/qml_layout` (877 lines, read) become C++ fakes in one `tests/support` header (a QML `QtObject` cannot be assigned
to a typed property); the 7 C++ test providers derive from `PanelProvider`; about 40 test uses of `property("...")`/`invokeMethod` on the provider;
`lib/qml/Telemetry/UX/README.md` (the contract) rewritten; MIGRATION.md. **Client (at the end):** `provider: device` lines unchanged; QML members move to
facets in its six components (41 uses) and `Main.qml` (36 uses, 16 of them `device.watchTraces` -> `device.plot.traces`); `ModbusExportDialog` takes
`modbusMap:` ([Main.qml:336](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/Main.qml#L336)); its C++ unchanged (3.6).
**Risk:** medium to high, the largest change here. Guards: `tests/qml_layout`, `dynamic_qml_configurator`, `qt_connection`, `endpoint_previews`, `qml_package`;
the client's `tests/run_all.py` with the KindWords screenshots compared before and after.
**PRs:** UX-4a `PanelFacet`, `PanelProvider`, `ModbusMap` (two real implementers; proves registration and qmllint); UX-4b `DeviceTree`, `TreePreviews`,
`TreeDrops`, `ValueDeclarations`; UX-4c `EndpointDetails`, `FieldActions`, `CallActions` (+ `BatchItemDetails`); UX-4d `WatchValues` and its sub-facets;
UX-4e `PlotFeed`, `BatchList`, with both examples of 3.7 as checks; UX-4f the provider's QML markers for facet members removed, README, MIGRATION.

---

## 4. Item 5: one way to open a transport

**The one way:** `setTarget(...)`, then `open(Opening)` on `SessionTransport`; `ConnectionSession::connectTransport()` calls it
([ConnectionSession.cpp:1621](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/ConnectionSession.cpp#L1621)). `Opening` is a value type with no conversion from an integer, so `open(0)` does not compile:

```cpp
namespace telemetry::integration::qt {
class Opening {                                         // what open() asks the device for
public:
    [[nodiscard]] static Opening descriptorOnly() noexcept;           // the Descriptor alone; nothing is written to the device
    [[nodiscard]] static Opening encoded(quint32 session) noexcept;   // the Encoded profile under a nonzero session
    [[nodiscard]] bool isDescriptorOnly() const noexcept;
    [[nodiscard]] quint32 session() const noexcept;                   // 0 for descriptorOnly()
private:
    explicit Opening(quint32 session) noexcept;
    quint32 session_ = 0;
    bool descriptorOnly_ = true;
};
class SessionTransport : public DeviceTransport {
    virtual void open(Opening opening) = 0;             // encoded(0) ends in transportError(), as open(0) does today
    // readManyCapability(), batchCapability(): each empty or not, as the device lists them
};
}
// ConnectionSession: state->transport->open(Opening::encoded(state->lastSession + 1));
```

What the device lists decides what it has: ReadMany and Batch stay independent. Read: TCP discovery admits `read-many.bin` without `batch.bin` and the
reverse, needing `session.bin` with either ([Discovery.hpp:268-272](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/files/Discovery.hpp#L268-L272)); the client's last run_all output in this scratchpad has
`read-many-only` and `tcp-no-read-many` runs (that each passed is not established here). `ConnectionSession` never asks a zero session: it refuses at the
last one ([:1510](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/ConnectionSession.cpp#L1510)). **Requiring ReadMany is the caller's policy**: after `ready`, it checks `readManyCapability()` and closes with its own words.

| Entry point today | Verdict | Users (read) |
| --- | --- | --- |
| `TcpTransport::setTarget` + `open(quint32)` ([TcpTransport.hpp:30-33](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/TcpTransport.hpp#L30-L33)) | kept; `open` takes `Opening` | `ConnectionSession::connectTcpReference` ([.cpp:1498-1500](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/ConnectionSession.cpp#L1498-L1500)) |
| `TcpTransport::connectTo(host, port)` | removed -> `open(Opening::descriptorOnly())` | SDK `tests/link_transport/Push.cpp:341`, `Resource.cpp:367`; UX `tests/inspector_tcp/main.cpp:457`, 491 |
| `TcpTransport::connectToWithReadMany` | removed (`encoded()` admits a TRM1-only device) | its own tests and one document (S-13) |
| `TcpTransport::connectToWithEncoded` | removed (it is `open`) | `TcpTransport::open` ([.cpp:57-60](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/TcpTransport.cpp#L57-L60)), docs |
| `SerialTransport::setTarget` + `open(quint32)` | kept; `open` takes `Opening` | UX [SerialLink.cpp:84-85](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/Serial/SerialLink.cpp#L84-L85) |
| `SerialTransport::connectTo(port, baud)` | removed -> `open(Opening::descriptorOnly())` | SDK `tests/inspector_serial/main.cpp` (8 sites) |
| `SerialTransport::connectToWithEncoded` | removed (it is `open`) | UX [InspectorController.cpp:848](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/examples/inspector/InspectorController.cpp#L848); SDK `examples/read_many_uart/main.cpp:172`, nucleo README |
| `SerialTransport::setReadManyDiscovery(bool)` ([.hpp:42](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/SerialTransport.hpp#L42)) | removed (caller's policy) | UX InspectorController.cpp:843 and its `readManyDiscovery` property (.hpp:71, 249), `tests/inspector_qml/QmlInput.cpp:267`; SDK `tests/inspector_serial/Watchlist.cpp:195`, 272, `tests/read_many_serial/Bootstrap.cpp:177`, `examples/read_many_uart/main.cpp:386` |
| `SerialTransport::epochSession()`, `maxBodyBytes`, `min/maxBaudRate`, `exchangeTimeoutMs` | kept | SerialLink.cpp:72-76 |
| `LinkTransport::discover()`, `discoverWithReadMany(s)`, `discoverWithEncoded(s)` (protected, [.hpp:72-76](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/LinkTransport.hpp#L72-L76)) | one protected `discover(Opening)` | TcpTransport; serial after S-7 |
| `DescriptorDiscovery::reset(requireReadMany)`, `resetOptionalReadMany`, `resetOptionalEncoded`, `resetSerial(s, requireReadMany)` ([Discovery.hpp:105-137](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/files/Discovery.hpp#L105-L137)), `DescriptorBootstrap`'s copies | `reset()`, `resetOptionalEncoded(s)`, `resetSerial(s)` kept (separate functions already, no zero to confuse); `resetOptionalReadMany` and both `requireReadMany` flags removed | LinkTransport.cpp:163-171, SerialTransport.cpp:350; `tests/files_discovery`, `tests/read_many_serial/Bootstrap.cpp` (9) |
| `ConnectionSession::connectTcpReference`, `connectTransport` | kept (a convenience and the general door) | client [TcpMethod.cpp:64](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/methods/tcp/TcpMethod.cpp#L64), [EmulatedDeviceMethod.cpp:45](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/methods/emulated/EmulatedDeviceMethod.cpp#L45); UX TelemetrySession.cpp:243, 262 |

**Behaviour that changes (read):** a request for the Descriptor alone is now `Opening::descriptorOnly()`; a zero session still ends in a transport error on both
media, as today ([SerialTransport.cpp:316-323](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/SerialTransport.cpp#L316-L323), [LinkTransport.cpp:481-488](https://github.com/shpegun60/telemetry-sdk/blob/1443176/lib/integration/qt/LinkTransport.cpp#L481-L488)). A serial device without
`read-many.bin` under the old "require" flag was refused in discovery (`Refusal::Capability`); now it connects and the Inspector example closes it and says
why (Q10). Malformed capability files stay `Refusal::Capability`. **Migration.** SDK: the five transport and discovery headers and sources, about 30 test sites,
two examples, docs. UX: the Inspector example and three test files. Client: none. **Risk:** medium; serial is validated on hardware, so it runs on the
NUCLEO board. **PRs:** SDK-5 after S-7b (serial on LinkTransport), so SerialTransport changes once; UX-5 paired. Must not change: what each device profile
admits (`tests/link_transport`, `read_many_serial`, `device_files`, UX `inspector_tcp`).

---

## 5. Item 11: the rule for unused panel API

**Rule.** A member of a public panel stays, whether or not our client uses it, when it is an extension point that **works** (setting it changes what the
panel does or shows, or the signal is emitted when its event happens), is **documented** in the panel's header comment and the module README, and a
**check exercises** it (sets it or hears it). A member goes when it does nothing ("kept for hosts" with no effect), is a signal never emitted, is a
second name for one act, is a helper the panel itself does not use and a model already offers, or is a second implementation never reached.
Properties of internal components (delegates and rows such as `EndpointTreeRow`) are not extension points. Every removal is in MIGRATION.md; a host
that still sets one fails loudly at load. Kept by this rule, for example: `headerComponent`, `footerComponent`, `actionsComponent`, `infoPrefix`, `title`,
`emptyText`, `refusalText`, `contextHelp`, `progressShown`, `categoryFilter`, FileViewer's request signals, and the `framed` of WatchlistPanel and EndpointTreePanel (both work).

| Member | Verdict | Why (read) | Who changes |
| --- | --- | --- | --- |
| `EndpointPanel.framed`, `.scrolls` ([EndpointPanel.qml:26-29](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointPanel.qml#L26-L29)) | remove | its own comment: "neither changes anything any more" | client [DetailsDock.qml:26](https://github.com/shpegun60/telemetry-qt-client/blob/41a73af/app/qml/DetailsDock.qml#L26), `tests/details/DetailsWindowFixture.qml:22` |
| `EndpointPanel.emptyResponseText` ([:76-78](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointPanel.qml#L76-L78)) | remove | no reader | [UX README.md:111](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/README.md#L111) names it: fix |
| `EndpointPanel.groupRevealRequested` ([:66-70](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointPanel.qml#L66-L70)) | **keep** | emitted on every breadcrumb; the only way a host without a `DeviceTree` facet follows it (3.4) | add a check that hears it |
| `FileViewer.saveAsRequested` ([FileViewer.qml:100-101](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/FileViewer.qml#L100-L101)), `saveEditedCopy()` ([:179](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/FileViewer.qml#L179)) | remove | never emitted ([:21](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/FileViewer.qml#L21)); a second name for `saveCopy()` | none outside the file |
| `EndpointTreePanel.dragPaths(index)` ([EndpointTreePanel.qml:311-334](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointTreePanel.qml#L311-L334)) | remove | the panel does not call it; the model's `pathOf` gives the same | `tests/qt_connection/main.cpp:2612-2634` builds its oracle from `pathOf`. WatchlistPanel's `dragPaths` stays: the panel uses it ([:2835](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/WatchlistPanel.qml#L2835)) |
| `EndpointTreeRow.tableMode` and the second row layout ([EndpointTreeRow.qml:62](https://github.com/shpegun60/telemetry-ux/blob/7155ad1/lib/qml/Telemetry/UX/EndpointTreeRow.qml#L62), 379, 717-779, 791) | remove | internal delegate; its one instance sets `true`; the other branch is never drawn | UX `tests/endpoint_previews/ui.cpp:379`, `qml_layout/main.cpp:115`, `qt_connection/main.cpp:167`, `qml_package/Literal.cpp:177`; client `tests/DetailsUiCheck.cpp:307` |

The rest of Q-5 (`closeRootRow`, `finishEdit`, `pencilRoom`, `foldedPreview`; the client's `togglePolling`, `connectOrDisconnect`) is internal dead code: remove.
**Migration:** UX four QML files and five tests; client one line of `DetailsDock.qml`, one fixture line, one assert. **Risk:** low. **PR:** UX-2, early.

---

## 6. The order of the PRs

| # | Repo | PR | After | Note |
| --- | --- | --- | --- | --- |
| 1 | SDK + UX | SDK-1 one `ValueStatus`, one set of names (C++, JS); UX-1 paired | - | Cortex-M7 job locally |
| 2 | UX | UX-2 unused panel API (section 5) | - | |
| 3 | UX | UX-3a `problem`, UX-3b `Outcome` (2.3 with its two checks), UX-3c intervals | UX-2 | three small PRs |
| 4 | UX | UX-4a ... UX-4f facets | UX-3 | one panel family each; the 3.7 examples as checks in UX-4e |
| 5 | SDK + UX | SDK-5 one opening API (`Opening`); UX-5 Inspector | S-7b | NUCLEO run for serial |
| 6 | client | pins to the new SDK and UX; sections 2, 3, 5 in the client | all | run_all.py and screenshots before merging |

UX-4 can start in parallel with SDK work; nothing in sections 2, 3 and 5 needs the SDK changes. The client stays on its pins until row 6.

---

## 7. Questions that are the owner's

- **Q1 `TypeMismatch`.** Drop it (no client produces it; no observable status changes, 1.1), or keep it and add it to JS? Recommend: drop.
- **Q2 Lifecycle names (N1) in the same pass:** JS Static `openSession(session, header)` -> `admit(header, session)`, `invalidateAdmission` -> `invalidate`; C++ Static loses
  `admitDescriptor`, `invalidateAdmission` and the client-level `confirmSessionClosed`. Recommend: yes. Risk: the JS argument order changes.
- **Q3 Deprecated aliases** for one release? Recommend: none; the only outside user is UX, in a paired PR. Risk: an unknown outside user.
- **Q4 `failed` into `Refused`.** Settled by the reading (2.3): every `failed` is a request never handed off; a loss after handoff is `OutcomeUnknown` -> `Unknown`.
  Recommend: merge, add `Differs`, no `Failed`. Risk: a future backend breaking the handoff rule; the two checks of UX-3b guard it.
- **Q5 Reach of the `problem` rule:** UX now; the client's own seven `error` properties at the client move (optional); the SDK keeps `ConnectionSession::lastError`
  (a Qt idiom, many uses). Recommend: as stated. Risk: `lastError` and `problem` side by side.
- **Q6 The provider's flat members:** remove their QML markers, keep the C++ methods (recommended); keep both (two QML names per idea); or remove both
  (about 2,000 test calls rewritten). Risk of the recommendation: C++ and QML name some members differently.
- **Q7 QML-creatable facets** for a backend in QML alone? Recommend: not now; a creatable subclass can be added later without a break.
- **Q8 Names:** `PanelProvider`, `PanelFacet`, the facets of 3.2 and their members (3.3, the facet's own prefix dropped). Recommend: approve or rename before UX-4a; then frozen.
- **Q9 The typed opening:** `Opening::descriptorOnly()` / `Opening::encoded(session)` (recommended), or two overloads `open(DescriptorOnly)` and `open(quint32)`
  with a tag type (a plain 0 then picks the session overload and is refused). Risk: none either way; `Opening` keeps one function.
- **Q10 Requiring ReadMany** moves to the caller (the Inspector example closes and says why). Recommend: yes. Risk: the refusal's words change.
- **Q11 Files panel:** typed to `DeviceFilesModel`/`DeviceFileTransfers` now, an abstract facet only with a second backend. Recommend: yes.
- **Q12 Feeding `WatchTraces` from one's own samples - decided 2026-12-20: yes, in UX-4e.** Two public methods, under the live rules
  every reading already follows (the last ten minutes and at most 65,536 readings per path, the oldest dropped first):
  `append(const QString& path, TraceReading reading)` for one sample and `append(const QString& path, std::span<const TraceReading> readings)`
  for a burst of high-rate samples at once (one notification per call, not per sample). Each `TraceReading` carries its own time
  (`ns`, the sample's own timestamp), so a backend that samples faster than it delivers keeps the true times. The memory cap and window
  are the same as for every other trace; no unbounded growth (`setRecorded`/`appendRecorded` stay for recordings only).
