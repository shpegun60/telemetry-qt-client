# The emulated device

A Telemetry device that runs inside the program, for trying the program, and for
writing your own client, without a board. In the program it is the
**Emulated device** entry of the device list:
- Connect starts it on a free localhost port and connects.
- Disconnect closes it.
- While connected, **Device → Emulated device settings…** changes its simulated
  Voltage and Current, pauses its Counter, and shows its state and the requests it
  served.

The values are simulated, not readings from an instrument.

The same code builds twice:

- `telemetry_demo_device`, a library the program links (`DemoDevice` is its Qt
  front; `Device`, `ConfigStore` and `DeviceServer` are the device).
- `telemetry-demo-device`, a windowless executable, built only with the checks
  (`TELEMETRY_CLIENT_BUILD_CHECKS`), for the checks that need the device in another
  process.

It listens on localhost only and accepts one client. It keeps its configuration
across reconnects. Socket dispatch, device callbacks and the window run on one Qt
thread.

## What it serves

| Endpoint | Kind | ID | Value/request |
| --- | --- | --- | --- |
| measure/Voltage | Read-only Field | 0 | F32 |
| measure/Current | Read-only Field | 1 | F32 |
| measure/Power | Read-only Field | 2 | F32 |
| measure/Counter | Read-only Field | 3 | U64 |
| signals/Signal01–Signal65 | Read-only Fields | 131072–131136 | F64, Voltage + 0…64 |
| device/Config | Read/write Field | 65536 | `emulator::Config`: Gain F32, Enabled Bool, SamplePeriodMs U32 |
| control/Reset | Command | 196608 (legacy 0) | Void |
| control/SetEnabled | Command | 196609 (legacy 1) | `emulator::EnableRequest`: enabled Bool |
| control/Scale | Service | 196608 (legacy 0) | `emulator::ScaleRequest`: value F32, factor F32 -> `emulator::ScaleReply`: result F32 |
| demo/adc/channel1/Gain | Read/write Field | 393216 | F32, finite, 0..10 |
| demo/adc/Config | Read/write Field | 327680 | `adc::Config`: RateHz U16 (1..50000), mode `adc::Mode` (Idle, Sampling, Hold), Averaging Bool |
| demo/adc/Reset | Command | 327680 | Void: Gain back to 1, Config to its defaults |

**The two descriptors:**
- **The default profile** is one tree of groups (descriptor v3.1) with type
  names: `measure`, `device`, `signals`, `control`, and `demo` with `adc` and
  `adc/channel1` nested in it. Every path the flat descriptor had stays as it
  was, so saved projects keep working, and the Fields keep their IDs, since
  `measure`, `device` and `signals` are still the first three groups.
  Commands and Services take their group's index too, so `control`'s moved
  from group 0 to group 3. An older project's dotted Watchlist key
  (`device.Config.Gain`) still reads as the same path.
- **The `demo/adc` branch** shows what the group tree adds: subgroups at more
  than one level, Fields and a Command side by side in one group, scoped type
  names (`adc::Config` and `adc::Mode` beside `emulator::Config`), and named
  handles: `Device.cpp` reads, writes and calls it through
  `telemetry::endpoint<model, "demo/adc/channel1/Gain">`, a path the build
  checks once.
- **The legacy profile** (`--legacy-profile`, the original fixture) keeps the
  flat descriptor with no type names, so its bytes stay those of v3.0.
- **`/telemetry/values.bin`** is built with `TreeValuesFile.hpp`, a copy of the
  SDK's `ValuesFile` that takes the number of Fields as a parameter. The
  SDK's own one does not compile for a group-tree model yet; remove the copy
  when it does.

**Config writes:**
- All members are validated before any value changes.
- Gain must be finite and in 0..10.
- SamplePeriodMs must be in 1..60000.
- The device, not the client, decides whether a value is accepted.

**Reset** zeroes the Counter and restores Config: to the stored configuration when a
configuration file is in use (below), otherwise to the factory defaults.

**Scale** refuses non-finite input or result.

**Power** is Voltage × Current × Gain while enabled.

**The Counter** advances on a Qt timer at SamplePeriodMs. The window refreshes
separately every 100 ms. Timer intervals are not real-time guarantees: the operating
system can delay or coalesce timer events.

## Protocol profile

Ordinary start advertises the combined ReadMany/Batch TCP profile:
1. The client first chooses its session through the connection-owned
   `/telemetry/session.bin` Resource.
2. It then validates `/telemetry/read-many.bin` (`TRM1`) against that session and the
   Descriptor.
3. `/telemetry/batch.bin` (`TBM1`) uses the same session.

**Wire format and bootstrap:** this changes no Encoded or Resource wire format, and
bootstrap calls no device getter and no mutation.

**Demo files:** in the default profile the device also lists files for the Device
files dock, after the Descriptor, which stays file 0: `/logs/events.csv` (240 made-up
rows), `/config/settings.csv` (the configuration's defaults as a table),
`/data/capture.bin` (1 MiB: `TLMCAP01`, a 64-bit sample count, then little-endian
int16 samples of a sine) and `/readme.txt`. They are made once at start and are
not live. The legacy profile keeps the Descriptor alone.

`/config/settings.csv` and `/data/capture.bin` can be written, as a whole file of
the same size: the pieces of a write are kept apart and applied when the final one
completes the file. `settings.csv` has `save()`, so the client is told it is kept;
`capture.bin` has none, so a write lasts until the emulator closes and the client
says "kept until the device restarts". Nothing is written to disk.

**Capabilities:** both allow up to 32 items and 4096-byte payload budgets. The
transport buffers are 8192 bytes each, and incoming pending bytes are limited to
16384.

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
  `control/CommitConfiguration` Void Command (ID 196610; 2 in the legacy
  profile).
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
telemetry-demo-device --port 0 --quit-after 10000
telemetry-demo-device --self-test
telemetry-demo-device --pause
telemetry-demo-device --legacy-profile
telemetry-demo-device --read-many-only
telemetry-demo-device --watch-load --port 0
telemetry-demo-device --config-file C:/example/device-config.json
```

- `--port 0` chooses a free port and prints one JSON ready line to stdout
  (`{"ready":true,"host":"127.0.0.1","port":…}`).
- `--quit-after` is in milliseconds.
- A graceful exit prints a JSON summary with the write, Command and Service counts
  and the requests served, so checks can see an unexpected replay.
- `--pause` starts with the Counter paused.
- `--legacy-profile` keeps the original Descriptor and operations 1–4, for
  compatibility checks.
- `--read-many-only` advertises ReadMany without Batch.
- `--trace-encoded` prints Encoded reply bytes, for bounded local tests.
- `--watch-load` serves the Watchlist load profile (WL-6, WL-7) instead of the
  demo's: 8192 f32 values in 128 groups of 64 (`load00.V00` to `load127.V63`;
  its descriptor is packed at compile time, so LoadProfile.cpp alone is built
  with a larger constexpr budget), 16 structs
  of 64 bytes (`structs.S00` to `S15`), 8 arrays of 256 bytes (`arrays.A0` to
  `A7`) and one array of 6 KiB (`arrays.Big`), larger than a Batch reply can
  carry. Every value moves a little at each read. The summary adds `loadReads`.
  Only this executable has it; the client's own emulated device does not. It
  cannot be combined with `--legacy-profile` or `--config-file`.
- `--self-test` runs the native model check; it is registered with CTest, and
  with `--watch-load` checks the load profile instead.

No option touches hardware. Its checks are described in
[tests/README.md](../tests/README.md).
