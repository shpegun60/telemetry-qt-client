# Static and Dynamic clients: one GUI client, two symmetric SDK clients

Decided by the owner on 2026-11-11. Audit of `telemetry-sdk` main `b5fa34f` and
`telemetry-ux` `fix/command-keeps-watchlist` `8ba86d8`, read-only.

## The decision

- **The GUI uses the Dynamic client only.** QML windows and the web UI in
  `telemetry-ux` drop the Static (generated, typed) provider. A GUI runs on a PC,
  where a runtime schema costs nothing, works with any device without a rebuild,
  and was already ahead (ReadMany, interleaved writes, row writes). Two GUI
  providers at parity doubled every feature.
- **The SDK keeps both clients, symmetric in essence.** The Static client is for a
  client on another microcontroller and for any typed C++ program (also on a PC:
  a test bench, a command-line tool). Both perform the same operations with the
  same statuses and outcomes.
- **Symmetric means the same essence, not the same shape.** Each client keeps the
  API style that suits its task: Static — typed members checked at compile time,
  no heap, caller-owned buffers; Dynamic — access by name or path, variant values,
  containers. Accidental differences (one idea, two names; a step one client needs
  without reason) are removed.

API work is judged on three axes: (1) completeness, which must be symmetric;
(2) convenience of the Dynamic client; (3) convenience of the Static client.

## Axis 1 — completeness

Both clients sit on the same `DeviceClient` / `RequestQueue` core, so FIFO order,
timeouts, cancel/close/drain, status codes, OutcomeUnknown and Accepted/Executed
are already identical. Both support FieldRead, FieldWrite, Command, Service,
ReadMany (scalars) and Mixed Batch. Neither discovers capabilities by itself
outside Qt (the application passes the ReadMany/Batch capability records).

Gaps and accidental differences:

| Id | Difference | Size |
| --- | --- | --- |
| G1 | A decode failure: Static `status = CodecError`; Dynamic `Ok` with `valueStatus InvalidPayload` (the web layer normalises it) | S |
| G2 | A reply with the wrong wire operation in ReadMany/Batch: Static InvalidPayload, Dynamic TypeMismatch | S |
| G3 | A malformed ReadMany reply: Static still publishes each item's id and status, Dynamic none | S |
| G4 | Re-admission: Dynamic requires quiescence evidence before every re-admit and a rising session; Static only after a recovery, the rising generation left to the backend | M |
| G5 | Locking: Static takes a Lock policy, Dynamic is NoLock — deliberate (owner-only PC client); document it | — |
| G6 | No portable (Qt-free, heap-free) discovery of the descriptor header and the ReadMany/Batch capability records for a microcontroller client | M |
| G7 | The generated Static client is compiled but never linked in the required "Cortex-M7 compile and link" job | S |
| N1 | Names differ for one idea: `admit`/`admitDescriptor`, `session`/`generation`, `readField`/`read`, `invalidate`/`invalidateAdmission`, `confirmQuiescence`/`confirmSessionClosed`; two enums both named `StaticValueStatus` | S |

## Axis 2 — Dynamic convenience (a PC)

The smallest realistic program for read, write, ReadMany of 32, a Command, a
3-step Batch and OutcomeUnknown is about 42 lines and 22 SDK names. What costs:
writing a plain value needs a `DynamicValueWriter` with original bytes, scratch
and a prepared handle; lookups exist only as `findField(group, name)` (none for
Commands, Services or paths); workspace array sizes must be guessed; ReadMany and
Batch compile only after raising the callback space from 192 to 640/1536 bytes; a
value is a borrowed view valid only inside the callback; Batch needs exact-size
payloads and caller scratch; an ordinary reconnect needs `confirmQuiescence` with
three booleans.

Improvements, by benefit for cost: **D1** bind by name or path, plus
findCommand/findService (S); **D2** `writeField(binding, value)` that encodes
scalars and enums from a plain value (S–M); **D3** a PC profile — a schema that
owns heap storage sized from the descriptor, and an alias with callback space for
ReadMany and Batch (S); **D4** an owned value copy usable after the callback (M);
**D5** a Batch request builder that owns its payloads and scratch (M).

## Axis 3 — Static convenience (a microcontroller, typed C++)

The same program is about 30 lines and 14 SDK names. What costs: the status is in
`r.status` for single operations but `r.operation.status` for ReadMany and Batch;
`get<I>()` returns a reference in ReadMany but an optional in Batch; generic
lambdas need `.template get<I>`; `value()` aborts without a value and `valueIf`
exists only in Batch; Batch storage must outlive the completion, allows one
exchange in flight, and its type needs `CodecPolicy` and `decltype`; the items are
passed twice.

Improvements: **S1** one value-status enum, the same `get<I>` shape in ReadMany and
Batch, `valueIf` on ReadMany items (S); **S2** a free `client::get<I>(result)` (S);
**S3** generated aliases such as `api::client::BatchStorage<Items>` that hide
`CodecPolicy` (S); **S4** portable heap-free discovery, closing G6 (M); **S5** link
the generated client in the Cortex-M7 job with size and stack budgets, closing G7
(S).

For both: **N1** align the names, keeping deprecated aliases (S); **N2** one rule
for G1–G3, with `tests/sdk_conformance` extended to the failure paths (S–M);
**N3** one re-admission rule, G4 (M).

## The Static provider in the GUI layers

Removing it deletes `StaticConfiguratorProvider`, `StaticConfiguratorBinding.hpp`,
`StaticConfigurator.md`, the `static_configurator` CMake component, the
`telemetry-ux-codegen` package (it exists only for Static output), the tests
`static_qml_configurator`, `codegen_qml`, `web_starter`, the example
`codegen_qml`, and the web `staticAdapter`/`createStaticProvider`. It changes the
Static branches of `createSessionProvider`, several test matrices (qml_layout
SearchProviders, presentation_metadata, web_configurator, session_provider,
watchlist_scaling, web_element, websocket_transport), the web device starter, the
project starter and the documents that describe the Static GUI path. The panels,
`TelemetryUX::configurator`, `PresentationOverlay`, `TrendHistory`,
`WatchSample.hpp`, the web renderer and the Dynamic/Session providers stay — the
Dynamic path shares them.

In the SDK, the `qml` codegen target, `--ux-starter`, the UX extension seam, its
packaging, tests, CI steps and documents go; the generated C++/JS/TS,
`connectStatic`, `--structural-metadata` and `--wire-editing` stay.

**Branch protection:** the required checks "Installed codegen (ubuntu-24.04)" and
"Installed codegen (windows-2022)" run only the SDK's UX codegen extension and
become empty when it goes. The owner changes branch protection in slice B4.

## Status (13 December 2026)

Since AC-1i the two clients stand on frozen APIs: SDK 1.0.0 (`d0722a1`, API frozen, descriptor metadata [3,1]) and UX 1.0.0 (`15eb6e0`), each with a checked `api/listing.txt`. The rows below are the state of 13 December and remain true. A listing guards part of the interface, not the compatibility of behaviour, so the symmetry suites stay important. No tag exists yet.

| Slice | State |
| --- | --- |
| B1-B4 | Done with R4 in UX (30 November 2026): the Static GUI, the generated QML and `telemetry-ux-codegen` out |
| B5 | Done ([SDK #108](https://github.com/shpegun60/telemetry-sdk/pull/108)): the generator emits C++, JS and TS only |
| A1 | Done ([SDK #105](https://github.com/shpegun60/telemetry-sdk/pull/105)); the closed-session confirmations are A5's `confirmQuiescence` ([SDK #113](https://github.com/shpegun60/telemetry-sdk/pull/113)). One `get<I>()` shape for a ReadMany and a Batch item, used directly or as an optional ([SDK #114](https://github.com/shpegun60/telemetry-sdk/pull/114)): S1 closed |
| A3 | Done ([SDK #107](https://github.com/shpegun60/telemetry-sdk/pull/107)): G7 closed |
| A6, A7, A8 | Done ([SDK #109](https://github.com/shpegun60/telemetry-sdk/pull/109)): D1 (already there), D2, D3, D4, D5 |
| A2 | Done: C++ ([SDK #110](https://github.com/shpegun60/telemetry-sdk/pull/110)), JS and TS with the four-surface conformance on a corrupted and a lost reply ([SDK #112](https://github.com/shpegun60/telemetry-sdk/pull/112)), and the C++ Dynamic Batch keeping its items' outcomes ([SDK #113](https://github.com/shpegun60/telemetry-sdk/pull/113)): G1, G2 and G3 closed |
| A5 | Done ([SDK #113](https://github.com/shpegun60/telemetry-sdk/pull/113)): G4 closed by the rule below |
| A4 | Done ([SDK #111](https://github.com/shpegun60/telemetry-sdk/pull/111)): `files::DescriptorDiscovery`, the discovery without Qt or heap, with `DescriptorBootstrap` its Qt face; on a Cortex-M7 3.4 KB of code and a 200-byte frame, no allocation (G6 closed) |

The owner chose the rules on 13 December 2026. **A2**, the Dynamic form
throughout: a reply that cannot be decoded, or one for another operation, is an
operation that succeeded with `InvalidPayload` on its value - the Static
`Result<T>` carries `valueStatus` beside `status`, so "the device did it" stays
apart from "the reply could not be read" (G1); a wrong wire operation is
`InvalidPayload`, and `TypeMismatch` stays for a schema contract that does not
match (G2); a malformed ReadMany reply publishes no items, neither ids nor
statuses (G3). **A5**: every re-admission needs confirmed quiescence and a new
session generation, and the local monotonic generation is kept apart from the
session ID on the wire (G4).

## Slices, one pull request each

UX first; SDK CI pins a UX revision, so it keeps working while they land, and B5
removes those pinned-UX steps in the same pull request.

| Slice | Content | Checks |
| --- | --- | --- |
| B1 | The Qt Static provider: files, CMake target and component, its test and CI step, the static halves of qml_layout and presentation_metadata, documents | "Installed generated QML example", "Installed pure Qt Configurator" |
| B2 | Generated QML: `examples/codegen_qml`, `tests/codegen_qml`, the QML generators, CI steps | the same job |
| B3 | Web: the static adapter and provider, the web starter, the starter's Static mode; test matrices reduced to Dynamic | "Installed web Configurator" |
| B4 | Retire `telemetry-ux-codegen` and the installed-codegen job; **owner changes branch protection** | "Exact SDK + UX integration" |
| B5 | SDK: remove the `qml` target, `--ux-starter`, the extension seam, packaging, tests, CI steps, documents | Generated SDK, Generated Qt QML SDK, Windows installed client, source style |
| A1 | N1 + S1 + S2 + S3, with deprecated aliases | read_many, batch (static and dynamic), dynamic_client, async_client, ARM modules, sdk_conformance |
| A2 | N2: one rule for G1–G3; conformance extended to failure paths and OutcomeUnknown | sdk_conformance, shared C++/JS/TS async contracts |
| A3 | S5: link the generated client in the Cortex-M7 job | "Cortex-M7 compile and link" |
| A4 | S4: portable discovery | ARM link, async_client |
| A5 | N3: one re-admission rule | dynamic_client, async_client, transport_dma |
| A6 | D1 + D3 | dynamic_client, read_many, batch, qt_batch, qt_read_many |
| A7 | D2 | the same |
| A8 | D4 + D5 | the same |
