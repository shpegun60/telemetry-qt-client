# The emulated device

A Telemetry device that runs inside the program, for trying the program, and for
writing your own client, without a board. In the program it is the
**Emulated device** entry of the device list:
- Connect starts it on a free localhost port and connects.
- Disconnect closes it.
- While connected, **Device → Emulated device settings…** chooses the model it
  serves (Rich, Basic or Large, below), changes its simulated Voltage and
  Current, pauses its Counter, and shows its state and the requests it served.
  A new model restarts the device; the program connects again at once and reads
  the new descriptor, the window staying open.

The values are simulated, not readings from an instrument.

The same code builds into three targets:

- `telemetry_demo_device_lib`, a library the program links (`DemoDevice` is its Qt
  front; `Device`, `ConfigStore` and `DeviceServer` are the device; the Rich and
  Large models are under `rich/`).
- `telemetry-demo-device`, the device without a window in a process of its own,
  built beside the program: `telemetry-demo-device --port 5577` serves the Rich
  model at `127.0.0.1:5577` for a client you write, and the checks start it the
  same way. `--help` lists its options.
- `telemetry_demo_load_profile`, 8192 values for the Watchlist's checks
  (`--watch-load`). `telemetry-demo-device` has it only when the checks are built
  (`TELEMETRY_CLIENT_BUILD_CHECKS`).

In the program the device runs on a thread of its own (`DemoEngine`: simulation clock, server, files), so a busy window - a project opening, Plots repainting under a drag - does not stop it producing and pushing values (rows a client polls still wait for the window, and a very long stall makes the device skip pushes by design). The window reaches it only through `DemoDevice`, by queued calls it waits for; nothing the device owns is touched from the window's thread, and `DeviceStats` (atomics) is what a check reads. Disconnect and exit stop the device, hand the engine back, then quit and wait for the thread. `Options::ownThread = false` keeps it on the calling thread, as the windowless executable and the one check that steps between a request and its reply do. It listens on localhost only and accepts one client. It keeps its configuration
across reconnects.

## The models

| Model | What it serves | Fields | Descriptor |
| --- | --- | ---: | ---: |
| **Rich**, the default | the Basic tree, then `power`, `types`, `actions`, `edge` and `waves` | 296 | 13,236 bytes |
| **Basic** | the original tree: `measure`, `device`, `signals`, `control`, `demo` | 72 | 3,656 bytes |
| **Large** | Rich, then `scale`: eleven banks of 64 values and one 6 KiB array | 1,001 | 32,706 bytes |

- **Every model starts with the Basic tree**, and the others mount their groups
  after it, so a path and an ID the Basic tree has are the same in all three:
  a saved project works with any of them.
- **The checks choose Basic**, the tree they count: the windowless executable
  with `--profile basic`, a check's own process with
  `demo::setDefaultProfile(emulator::Profile::Basic)` before it makes a device.
  People get Rich.
- **A configuration file** (`--config-file`) is served with Basic only.
- **The Modbus map** (`/telemetry/modbus.bin`) is Basic's, laid out from its model. Rich and Large declare no map, so they list no such file, as the SDK's contract has it for a map not declared (`ModbusMap.md`); the client then says the device publishes no Modbus map. `tests` holds the check (`telemetry-demo-modbus-file-checks`).

### The Rich model

It is written the way the SDK's [group_tree](../third-party/telemetry-sdk/examples/group_tree/README.md)
example is: classes that know nothing of telemetry, one telemetry file per
branch, and one file that composes the model ([RichProfile.cpp](RichProfile.cpp),
and [LargeProfile.cpp](LargeProfile.cpp) for Large). The Basic tree's groups are
in [BasicTree.hpp](BasicTree.hpp), so all three models mount the same ones.

| Branch | Class | Telemetry file | What it is for |
| --- | --- | --- | --- |
| `power/metrology` | [Metrology.hpp](rich/power/Metrology.hpp) | [PowerTelemetry.hpp](rich/power/PowerTelemetry.hpp) | `phaseA..C/{Voltage, Current, Power, THD}`, `harmonics/phaseA..C/H1..H50` (% of H1), `Spectrum {Bins f32[64], Window, Limits {Min, Max}}` and `Energy`, f64. What a person reads off says its unit and how many digits after the point are enough (`.unit("V").decimals(1)`); the harmonics say neither, so they stand with every digit beside it |
| `types` | [Samples.hpp](rich/types/Samples.hpp) | [TypesTelemetry.hpp](rich/types/TypesTelemetry.hpp) | `scalars`: u8..u64, i8..i64, f32, f64 and bool, each writable beside a read-only twin at the type's extreme (`U8Max`, `I64Min`, `F32Max`, `F64Min`, `BoolTrue`); `enums`: `Mode`, `Level` (codes -2 and -1 among them), `Unnamed` (a code `Mode` does not name); `structs`: `Nested` (three levels: Outer, Middle, Inner), `Points` (an array of structs), `Calibration` (a struct holding an array); `arrays`: `Bytes` u8[16], `Wave` i16[32], `Flags` bool[8]; `Limited`, which refuses a write outside 0..100 |
| `actions` | [Actions.hpp](rich/actions/Actions.hpp) | [ActionsTelemetry.hpp](rich/actions/ActionsTelemetry.hpp) | Fields, Commands and Services in one group: `Speed`, `Runs`; `Reset` (no argument), `SetSpeed` (two arguments; a ramp over 10 s is refused), both marked with `.ask("...")`, so a client asks a person before it sends them; `Measure` (returns a struct), `Sweep` (answers after 2.5 s), `Calibrate` (always fails) |
| `edge` | [Edge.hpp](rich/edge/Edge.hpp) | [EdgeTelemetry.hpp](rich/edge/EdgeTelemetry.hpp) | `level1/.../level7/Depth`, eight levels with `edge`, the deepest a descriptor allows; a Field whose name is 63 bytes, one short of the ceiling; `chain/only/child/Value`, groups of one child each; `mixed` with a subgroup, a Field, a Command and a Service; `empty`, a group with nothing in it |
| `waves` | [Waves.hpp](rich/waves/Waves.hpp) | [WavesTelemetry.hpp](rich/waves/WavesTelemetry.hpp) | the signals for the Plot and the Trend, below |
| `scale` (Large only) | [Bank.hpp](rich/scale/Bank.hpp) | [ScaleTelemetry.hpp](rich/scale/ScaleTelemetry.hpp) | `bank00..bank10/V00..V63`, and `Big`, f32[1536] (6 KiB), more than a Batch reply carries |

**The signals** are computed from this computer's monotonic time at each read,
so what a graph shows is what a device would have answered at that moment.
`waves/Config {Amplitude = 1, Offset = 0, FrequencyHz = 1}` scales the analogue
waves and sets the fundamental f0; a frequency outside 0.01..20 Hz, or an
amplitude or offset past ±1e6, is refused. The names say the role, not the
hertz, so a written frequency never makes a name wrong; a change of frequency
keeps every wave's phase, so nothing jumps.

| Field | Type | Signal | The case it shows |
| --- | --- | --- | --- |
| `Sine`, `SineSlow`, `SineFast` | f32 | sine at f0, f0/5 and 5·f0 | the reference; slow and fast beside it |
| `SineAliased` | f32 | sine at 50·f0 | faster than any poll: the graph shows its alias |
| `Harmonic` | f32 | f0 with 0.3 of its 3rd, 0.15 of its 5th, 0.08 of its 7th | a flat top |
| `Square`, `Saw` | f32 | f0/2 square, f0/4 rising saw | steps drawn as steps |
| `Step`, `Ramp` | f32, f64 | an edge every 10 s; up by Amplitude every 10 s, back every 60 s | the next change; follow and fit |
| `Noise`, `NoisySine` | f32 | sigma 0.1·A; a sine with sigma 0.2·A | autoscale and Measure's min, max and mean |
| `Burst`, `Drift` | f32 | 1 s of 10·f0 every 5 s; a bounded random walk over about 100 s | sparse activity; long spans in the Trend |
| `Hold100ms`, `Hold1s` | f32 | the sine sampled every 100 ms or 1 s, held between | a device slower than the poll: stairs |
| `State`, `Pulse`, `Counter` | enum `waves::State` (Idle 0, Run 1, Fault -1), bool, u16 | Idle 3 s, Run 5 s, Fault 1 s; high 0.5 s in 2 s; +100 a second, wrapping | categorical lanes, a negative code, a wrap |
| `Big`, `Tiny` | f64, f32 | 1e9 + sine; 1e-6 · sine | tick labels at both ends of the scale |

`power/metrology` reads as a three-phase meter: 230.0, 229.4 and 230.8 V, each
swinging 0.4 % over 37 s with 0.05 V of noise; 12 A, and 18 A for 15 s of every
minute, phase B 20 s after A and C 40 s; Power at a power factor of 0.92; THD
between 3 and 6 %, higher under load. `Energy` is what the three phases have
taken, 1284.50 kWh when the emulator begins and a hundredth more every 4 s: in
the Watchlist two digits move slowly, and its tooltip has the rest. A harmonic
is 30/n % of H1 for odd
orders to the 13th, 8/n % above, 0.3 % for even ones, each swinging 10 % at
1/7 Hz: H1..H16 is more curves than a Plot has colours. The `Spectrum` is the
DFT of a waveform with lines at bins 1, 3, 5 and 7, its fundamental 1-3 % off
its bin, taken through `Window` (Rect, Hann or Flattop, a write that shows in
the skirts) and held within `Limits` (Min must be below Max); a written `Bins`
is not kept, since it is measured.

**The slow Service:** the device answers `actions/Sweep` at once, and the device
server holds a successful reply back for 2.5 s before sending it, as a device
busy with a long operation would; a refused Sweep answers at once. Nothing else
is served meanwhile.

**Not here:** a write-only Field, which the SDK does not declare.

## The Basic tree

| Endpoint | Kind | ID | Value/request |
| --- | --- | --- | --- |
| measure/Voltage | Read-only Field | 0 | F32 |
| measure/Current | Read-only Field | 1 | F32 |
| measure/Power | Read-only Field | 2 | F32 |
| measure/Counter | Read-only Field | 3 | U64 |
| signals/Signal01–Signal65 | Read-only Fields | 131072–131136 | F64, Voltage + 0…64 |
| device/Config | Read/write Field | 65536 | `emulator::Config`: Gain F32, Enabled Bool, SamplePeriodMs U32 |
| control/Reset | Command | 196608 | Void |
| control/SetEnabled | Command | 196609 | `emulator::EnableRequest`: enabled Bool |
| control/Scale | Service | 196608 | `emulator::ScaleRequest`: value F32 (V), factor F32 (V/V) -> `emulator::ScaleReply`: result F32 (V, 0..300) |
| demo/adc/channel1/Gain | Read/write Field | 393216 | F32, finite, 0..10 |
| demo/adc/Config | Read/write Field | 327680 | `adc::Config`: RateHz U16 (1..50000), mode `adc::Mode` (Idle, Sampling, Hold), Averaging Bool |
| demo/adc/Reset | Command | 327680 | Void: Gain back to 1, Config to its defaults |

**The Basic tree:**
- **One tree of groups** (descriptor v3.1) with type names: `measure`,
  `device`, `signals`, `control`, and `demo` with `adc` and `adc/channel1`
  nested in it. A group's number is its place in the tree, shared by Fields,
  Commands and Services, so `control` is group 3. Paths are written
  `group/.../endpoint.member[i]` only (`device/Config.Gain`); a dotted key such
  as `device.Config.Gain` is not a path.
- **The `demo/adc` branch** shows what the group tree adds: subgroups at more
  than one level, Fields and a Command side by side in one group, scoped type
  names (`adc::Config` and `adc::Mode` beside `emulator::Config`), and named
  handles: `Device.cpp` reads, writes and calls it through
  `telemetry::endpoint<model, "demo/adc/channel1/Gain">`, a path the build
  checks once. The Rich and Large models check that the Basic tree's IDs
  above are theirs too.
- **`/telemetry/values.bin`** is the SDK's `ValuesFile` over each model's
  descriptor.

**Config writes:**
- All members are validated before any value changes.
- Gain must be finite and in 0..10.
- SamplePeriodMs must be in 1..60000.
- The device, not the client, decides whether a value is accepted.

**Reset** zeroes the Counter and restores Config: to the stored configuration when a
configuration file is in use (below), otherwise to the factory defaults.

**Scale** refuses non-finite input or result.

**Power** is Voltage × Current × Gain while enabled.

**The Counter** advances on a Qt timer at SamplePeriodMs; a new period holds from
the write that sets it. The window refreshes
separately every 100 ms. Timer intervals are not real-time guarantees: the operating
system can delay or coalesce timer events.

## Protocol profile

The device advertises the combined ReadMany/Batch TCP profile (ReadMany alone
with `--read-many-only`, neither with `--no-read-many`):
1. The client first chooses its session through the connection-owned
   `/telemetry/session.bin` Resource.
2. It then validates `/telemetry/read-many.bin` (`TRM1`) against that session and the
   Descriptor.
3. `/telemetry/batch.bin` (`TBM1`) uses the same session.

**Wire format and bootstrap:** this changes no Encoded or Resource wire format, and
bootstrap calls no device getter and no mutation.

**Without ReadMany** (`--no-read-many`, the Basic model only) the device serves
no profile: its file list is the Descriptor and its own files, with no
`session.bin`, `read-many.bin` or `batch.bin`. A connection's session is the one
its first TEQ1 request names, and a client reads one Field per FieldRead. It is
the device a client meets when the firmware leaves the profile out, and
`check_tcp.py --no-read-many` holds its boundaries.

**The port** is the SDK's `qt::DeviceListener` (S1-A): one client at a time, a
second turned away, each new one starting over. `DeviceServer` here is what is
this device's own - its profiles, files, pushes, the slow Service and the trace -
behind the six calls the listener asks a device.

**Demo files:** every model also lists files for the Device
files dock, after the Descriptor, which stays file 0: `/logs/events.csv` (240 made-up
rows), `/config/settings.csv` (the configuration's defaults as a table),
`/data/capture.bin` (1 MiB: `TLMCAP01`, a 64-bit sample count, then little-endian
int16 samples of a sine) and `/readme.txt`. They are made once at start and are
not live.

`/config/settings.csv` and `/data/capture.bin` can be written, as a whole file of
the same size: the pieces of a write are kept apart and applied when the final one
completes the file. `settings.csv` has `save()`, so the client is told it is kept;
`capture.bin` has none, so a write lasts until the emulator closes and the client
says "kept until the device restarts". Nothing is written to disk.

To see what the client says of a device that does not take a file, start the program
with `--files no-room`, and it has room for 16 KiB, so for `settings.csv` and not for
`capture.bin`; or with `--files busy`, and it answers *not now* for five seconds from the
first piece on, and then takes what is written again. In a check: `Options::files`.

**Capabilities:** both allow up to 32 items and 4096-byte payload budgets. The
transport buffers are 8192 bytes each, and incoming pending bytes are limited to
16384.

**Pushes:** every model also serves `/telemetry/subscribe.bin` right after the
profile's files (after the Descriptor without a profile), so a client may
subscribe instead of polling (SDK `doc/DevicePushedValues.md`): up to 256
scalar Fields a subscription, Every or Changed, from 10 ms, a lease of 0.5 to
60 s. Pushes go out between replies on the emulator's own 5 ms timer - never
while a reply waits or is held back by the slow Service, and one due while the
socket still has bytes to send is skipped, as a busy device skips it. A
subscription ends with its connection. The summary line counts `pushes`, and
`tests/check_push.py` holds it.

**What the program does with them:** its Watchlist reads any number of scalar
Fields, in sequential portions of at most 32. No mutation is ever replayed.

**SDK use:** the device uses the SDK's `integration::tcp::Server`, its native
Model/Codec/Encoded dispatch and Resource Descriptor discovery. It copies no
protocol parsing and has no second client queue. Replies are copied before borrowed
SDK storage is released. The socket retires its queued output before the next
request is dispatched.

## Saving its configuration: optional

Without a configuration file the device never reads or writes one. The windowless
executable takes `--config-file <path>`:

- **The path:** its directory must exist; otherwise start fails and nothing is
  created.
- **A missing file** starts with the defaults.
- **An existing file** must be a valid version 1 or 2 JSON document with valid
  values; otherwise start fails without overwriting it.
- **Version 2** (what commits write) stores the exact F32 bits of Gain, negative
  zero included.
- **The extra Command:** with a file, the Descriptor advertises an additional
  `control/CommitConfiguration` Void Command (ID 196610).
  1. Write `device/Config`.
  2. Then invoke the Command explicitly.

**What each result means:**
- *Applied* and a successful readback describe live RAM, not storage.
- *Executed* for the Command means the file was replaced.
- *Failed* means it was not.

Reset and SetEnabled change the live state only.

**How the file is written:** with `QSaveFile`, without a direct-write fallback,
synchronously on the Qt thread. It promises nothing about flash endurance, a durable
flush after sudden power loss, or several processes writing one file. A real device
chooses its own storage and scheduling.

**After a lost reply:** a Command is never repeated after a disconnect. If the reply
to a commit is lost, its outcome is unknown: inspect the device; do not infer
success or commit again by itself.

**The fingerprint:** opting in changes the Descriptor fingerprint on purpose, so
clients rediscover it. Keep the file outside source and build trees.

## The windowless executable

```text
telemetry-demo-device --port 5577
telemetry-demo-device --port 0 --profile basic
telemetry-demo-device --port 0 --profile large
telemetry-demo-device --port 0 --quit-after 10000
telemetry-demo-device --self-test
telemetry-demo-device --pause
telemetry-demo-device --read-many-only
telemetry-demo-device --port 0 --profile basic --no-read-many
telemetry-demo-device --watch-load --port 0
telemetry-demo-device --profile basic --config-file C:/example/device-config.json
```

- `--port 0` chooses a free port and prints one JSON ready line to stdout
  (`{"ready":true,"host":"127.0.0.1","port":…}`).
- `--quit-after` is in milliseconds.
- A graceful exit prints a JSON summary with the write, Command and Service counts
  and the requests served, so checks can see an unexpected replay.
- `--profile` chooses the model: `rich` (the default), `basic` (the one the
  checks count) or `large`. It does not combine with `--watch-load`, and
  `--config-file` needs `basic`.
- `--pause` starts with the Counter paused.
- `--read-many-only` advertises ReadMany without Batch.
- `--no-read-many` advertises neither ReadMany nor Batch (see *Without
  ReadMany* above). It needs `--profile basic` and does not combine with
  `--read-many-only`.
- `--trace-encoded` prints Encoded reply bytes, for bounded local tests.
- `--watch-load` serves the Watchlist load profile (WL-6, WL-7) instead of the
  demo's: 8192 f32 values in 128 groups of 64 (`load00/V00` to `load127/V63`;
  its descriptor is packed at compile time, so LoadProfile.cpp alone is built
  with a larger constexpr budget), 16 structs
  of 64 bytes (`structs/S00` to `S15`), 8 arrays of 256 bytes (`arrays/A0` to
  `A7`) and one array of 6 KiB (`arrays/Big`), larger than a Batch reply can
  carry. Every value moves a little at each read. The summary adds `loadReads`.
  Only this executable has it; the client's own emulated device does not. It
  cannot be combined with `--config-file`.
- `--self-test` runs the native model check of every model, reads, writes,
  refusals and Services through their handles, and prints each model's Fields
  and descriptor size; it is registered with CTest, and with `--watch-load`
  checks the load profile instead.

No option touches hardware. Its checks are described in
[tests/README.md](../tests/README.md).
