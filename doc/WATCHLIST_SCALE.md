# The Watchlist at its limit

The owner asked on 14 November 2026 what the Watchlist does with many values
("what if it had 100,000 parameters?"), and whether it reads them in the best
way the protocol allows. The Watchlist held at most 1024 values
(`watchlistRowLimit`). This note gives the numbers measured at 32, 256 and 1024
values, what owned a cycle's time, and what would change it. On these numbers
the owner raised the limit to 8192 the next day (WL-7); the section "At 4096
and 8192 values" measures it. The window records whatever it reads, and a
recording takes as many: see "What a recording takes".

## How it was measured

- **The device:** the standalone emulated device with its `--watch-load` profile.
  - 1024 `f32` values in 16 groups of 64;
  - 16 structs of 64 bytes;
  - 8 arrays of 256 bytes;
  - one array of 6 KiB, which no Batch reply can carry.

  It ran on the same computer, over TCP on 127.0.0.1, with the demo device's
  ReadMany (32 items, 514-byte reply) and Batch (32 items, 4096 bytes each way)
  budgets.
- **The client:** the real application window, driven by
  `telemetry-qt-client-checks --watch-measure`.
  - It watches *N* values: scalars only, or **mixed**, meaning whole structs and
    arrays first, then scalars.
  - It polls at the chosen interval: a 3 s warm-up, then 15 s measured.
- **What was recorded:**
  - **The Watchlist's own pace:** cycles, exchanges a cycle by kind, the median
    cycle time and the period achieved.
  - **The client process's processor time.** It is a share of one core, so it
    can exceed 100 % on several.
  - **How late a 10 ms timer fired on the GUI thread:** "GUI lag", the stall a
    user would feel.
  - **Frames the window presented.**
- **The runner:** `tests/measure_watchlist.py` runs the 18 combinations. It is
  not part of `run_all.py` because it takes minutes.
- **Raw results:** [results.json](evidence/watchlist-scale-2026-11-15/results.json)
  and [results.md](evidence/watchlist-scale-2026-11-15/results.md).
- **Host:** Windows 11 on an Intel Core of family 6, model 183; Qt 6.12, MinGW
  15.1, release build.

**Not measured here:**
- recording to SQLite;
- a serial link;
- a device on another computer or on a microcontroller;
- render time per frame.

## Results

| Values | Kind | Interval | Cycle (median) | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max |
|---|---|---|---|---|---|---|---|
| 32 | scalars | 1000 ms | 5 ms | 1 ReadMany | 1.00 | 3.2 % | 1 / 2 ms |
| 32 | scalars | 250 ms | 6 ms | 1 ReadMany | 4.00 | 4.4 % | 1 / 4 ms |
| 32 | scalars | continuous | 5 ms | 1 ReadMany | 194.67 | 51.4 % | 1 / 4 ms |
| 32 | mixed | 1000 ms | 5 ms | 1 Batch | 1.00 | 3.2 % | 1 / 3 ms |
| 32 | mixed | continuous | 5 ms | 1 Batch | 191.59 | 56.9 % | 1 / 4 ms |
| 256 | scalars | 1000 ms | 39 ms | 8 ReadMany | 1.00 | 4.0 % | 1 / 2 ms |
| 256 | scalars | 250 ms | 37 ms | 8 ReadMany | 4.00 | 17.1 % | 1 / 4 ms |
| 256 | scalars | continuous | 40 ms | 8 ReadMany | 24.87 | 32.2 % | 1 / 4 ms |
| 256 | mixed | 1000 ms | 5 ms | 1 Batch | 1.00 | 5.4 % | 1 / 4 ms |
| 256 | mixed | continuous | 4 ms | 1 Batch | 192.15 | 60.8 % | 2 / 4 ms |
| 1024 | scalars | 1000 ms | 158 ms | 32 ReadMany | 1.00 | 8.2 % | 1 / 4 ms |
| 1024 | scalars | 250 ms | 159 ms | 32 ReadMany | 4.00 | 24.8 % | 1 / 4 ms |
| 1024 | scalars | continuous | 159 ms | 32 ReadMany | 6.20 | 31.5 % | 1 / 4 ms |
| 1024 | mixed | 1000 ms | 44 ms | 8 ReadMany, 1 Batch | 1.00 | 4.3 % | 1 / 2 ms |
| 1024 | mixed | 250 ms | 41 ms | 8 ReadMany, 1 Batch | 4.00 | 13.9 % | 1 / 5 ms |
| 1024 | mixed | continuous | 44 ms | 8 ReadMany, 1 Batch | 22.20 | 35.9 % | 1 / 3 ms |

The other two rows, 32 mixed and 256 mixed at 250 ms, are in the raw results.
Every combination kept its interval: none was behind. The Watchlist's pace
line ("A cycle of 1,024 values takes 160 ms") says the same in the window.

## Findings

1. **An exchange costs about 5 ms on this localhost link, whatever it carries.**
   - Measured: one ReadMany of 32 values, one Batch of 16 structs, or 32
     ReadManys at about 4.9 ms each.
   - Cause, measured: a cycle of 1024 scalars took 159 ms with the Qt
     connection session's 5 ms processing timer, and 46 ms with that timer set
     to 1 ms in a local build (see below).
   - So on TCP most of a multi-exchange cycle is time spent waiting for the
     session's next turn, not the wire or the device.
2. **Struct and array Fields in one Batch pay for themselves at once.**
   - 256 values in 16 structs: one exchange and 5 ms a cycle, against 39 ms
     for 256 scalars in 8 ReadManys.
   - 1024 mixed values: 8 ReadManys and 1 Batch, 44 ms, against 158 ms for
     1024 scalars.
   - The Batch also left out the 6 KiB array, as planned (checked by
     `check_watchlist_batch.py`).
3. **The window stays responsive at 1024 values.**
   - The GUI thread was never more than 5 ms late, continuous reading
     included.
   - The window presents one frame a cycle, and no more often than the
     display allows.
4. **The processor cost follows the cycles a second, not the row count alone.**
   - At 1 s, 1024 values cost 4-8 % of a core.
   - Continuous reading costs 30-60 % of a core however few values there are.
     It is low priority, but it does run as fast as the session lets it.
5. **What 1024 values cost elsewhere is not established.**
   - On the NUCLEO's 115 200-baud serial link the wire alone takes about 1.6 s
     for 1024 four-byte values (ReadCost.md in the SDK).
   - That link was not measured with the Client, which has no serial
     connection yet.

## What would change it

- **The session reacts to its replies instead of a timer.** The SDK's Qt
  connection session processes on a 5 ms timer.
  - Measured with that timer at 1 ms: 1024 scalars 159 → 46 ms a cycle, and
    32 scalars about the same (5 → 7 ms).
  - Continuous reading's processor cost rose from 32 % to 86 % of a core,
    so a faster timer is not the remedy.
  - The remedy would be processing when a reply or a submission arrives (the
    session already has `pumpSoon` for some paths).
  - It is an SDK change, for the owner to decide. Expected: a 1024-value
    cycle near the wire's own time on TCP.
- **More rows.** Measured since (WL-7, the section below): 8192 rows on TCP
  grow the cycle in proportion and leave the GUI responsive. The limits left are
  elsewhere:
  - the row model and the tree of rows (not measured beyond 1024);
  - recording, which took fewer values than the Watchlist holds until Client
    1.2.1 ("What a recording takes" below);
  - a serial link's bytes.

## At 4096 and 8192 values (WL-7)

On 15 November 2026 the owner let the Watchlist grow past 1024 values, and it
now holds 8192 (`watchlistRowLimit`). The same runner measured 32 to 8192
values, with the load profile grown to 8192 `f32` values in 128 groups of 64
(`load00.V00` to `load127.V63`; the first 16 groups keep their names). The
client was built with the SDK at #62, where an exchange no longer waits for the
session's 5 ms timer, and the UX library at WL-7. The machine was also building
and running other checks during part of the run, so the processor shares are
upper bounds. Raw results: [results.json](evidence/watchlist-scale-wl7-2026-11-15/results.json)
and [results.md](evidence/watchlist-scale-wl7-2026-11-15/results.md).

| Values | Kind | Interval | Cycle (median) | Period achieved | Exchanges a cycle | Client processor | GUI lag p95 / max |
|---|---|---|---|---|---|---|---|
| 1024 | scalars | 1000 ms | 44 ms | 1000 ms | 32 ReadMany | 8.1 % | 1 / 5 ms |
| 1024 | scalars | continuous | 45 ms | 46 ms | 32 ReadMany | 95.6 % | 2 / 4 ms |
| 4096 | scalars | 1000 ms | 163 ms | 1000 ms | 128 ReadMany | 17.9 % | 1 / 3 ms |
| 4096 | scalars | 250 ms | 161 ms | 250 ms | 128 ReadMany | 64.8 % | 1 / 4 ms |
| 4096 | mixed | 1000 ms | 145 ms | 1000 ms | 104 ReadMany, 1 Batch | 14.9 % | 1 / 4 ms |
| 8192 | scalars | 1000 ms | 371 ms | 1000 ms | 256 ReadMany | 35.1 % | 1 / 6 ms |
| 8192 | scalars | 250 ms | 385 ms | 500 ms, behind | 256 ReadMany | 79.7 % | 2 / 9 ms |
| 8192 | scalars | continuous | 340 ms | 347 ms | 256 ReadMany | 96.8 % | 2 / 8 ms |
| 8192 | mixed | 1000 ms | 337 ms | 1000 ms | 232 ReadMany, 1 Batch | 35.0 % | 1 / 5 ms |

What it shows:
- A cycle grows in proportion to the values: about 44 µs a value on TCP to
  127.0.0.1, 1024 values in 44 ms and 8192 in 340-370 ms. The ~5 ms timer of
  the earlier table is gone (1024 scalars: 158 ms then, 44 ms now).
- 8192 values keep a one-second interval with room to spare; a 250 ms interval
  is not kept above about 3000 values, and the Watchlist says it is behind.
- The window stays responsive at every size: the GUI thread's p95 lag is 1-2 ms
  and its worst 9 ms.
- The client's processor share at one second grows with the values, 8 % at 1024
  and 35 % at 8192; most of it is decoding and the rows' updates, not the wire.

## What a recording takes

Those runs polled through the provider alone. In the window **Read** and **Start
polling** record what they read. A recording takes 8192 values, the whole Watchlist,
since Client 1.2.1, and 2 KiB for each of them for what describes it: path, unit,
range, enum names, the spare room of the lists that hold them, and what the memory manager
keeps beside each piece. A path would have to be
some 900 characters long, for every value of a full list, to find no room. For such
a list the program finds how many fit and refuses before anything is read, with
names of 2,000 characters: "8,192 values are watched, and their
names are so long that a recording takes the first 4,017 of them. Remove 4,175 values
from the Watchlist to read or poll it." A list that grows past it while it is
recorded ends the recording with the same words, before a read is lost.

Measured on 24 December 2026 with the load profile's 8192 `f32` values: Read starts
the recording in 6 ms of the window's thread, and the description of the list is in the
file after 0.12 s. A value removed while the list is recorded takes 10 ms, 5 ms when
it is not. How long a pause of the disk such a recording rides out is in
[RECORDING_STORAGE.md](RECORDING_STORAGE.md#bounds-and-completion).

Client 1.2.0 took 4096 values at most and 1 MiB for what describes them, whichever
came first; for `f32` values with neither unit nor range:

| Length of a path | Values Client 1.2.0 takes |
|---|---|
| 10 to 64 characters | 3640 |
| 96 | 2725 |
| 128 | 2044 |
| 200 | 1820 |

## The timer experiment

On 15 November 2026 the client's copy of the SDK was built with
`ConnectionSession`'s processing timer at 1 ms instead of 5 ms. One run of 8 s
each, continuous reading:

| Values | Cycle at 5 ms | Cycle at 1 ms | Client processor at 1 ms |
|---|---|---|---|
| 1024 scalars | 159 ms | 46 ms | 86 % |
| 32 scalars | 5 ms | 7 ms | 66 % |

The change was reverted; no build with it was kept.

## Scrolling, and the rows made past the edge

On 15 November 2026 the Watchlist's list stopped making rows past its edge in
the background (telemetry-ux, `cacheBuffer: 0`). A row still being made when
the rows changed was dropped half made. Qt then either warned
"DelegateModel::cancel: index out range 19 0" or counted the row's controls as
still being created when the engine closed. The emulated-device check failed
34 of 90 runs that way, and none of 120 without the buffer.

**How it was measured:**
- One build: the client of 15 November 2026 with the SDK's 5 ms wait removed,
  and the UX with the change. Each run set the list's `cacheBuffer` to Qt's
  default 320 px or to 0 (`--cache-buffer`), the two alternating.
- 1024 values, scalars and mixed, at all three intervals; 15 s a run.
- **Scrolling:** `--scroll` moves the list through its rows and back, 40 px
  every 16 ms. The list showed 127-144 px, about six rows. Two runs of each
  combination.
- **Still:** the list does not move. One run of each combination.
- The offscreen platform with the software renderer, as in the table above.
  Other builds and checks were running on the host at the same time.
- **Raw results:** [scroll](evidence/watchlist-scroll-2026-11-15/scroll-results.json),
  [still](evidence/watchlist-scroll-2026-11-15/still-results.json), and the
  check's runs before and after (`demo-device-*.json` there).

| | Runs | GUI lag p95, median (range) | GUI lag max, median (range) | Frames/s, median | Client processor, median (range) |
|---|---|---|---|---|---|
| Scrolling, 320 px | 12 | 7 ms (5-29) | 13 ms (10-60) | 77 | 79 % (55-100) |
| Scrolling, 0 | 12 | 5 ms (4-19) | 11 ms (8-47) | 64 | 73 % (53-100) |
| Still, 320 px | 6 | 1 ms (1-2) | 5 ms (4-5) | 4 | 15 % (6-95) |
| Still, 0 | 6 | 1 ms (1-2) | 4 ms (2-6) | 4 | 16 % (5-96) |

The same comparison on the build before the SDK change gave the same picture
(`*-earlier.json` there).

**Findings:**
1. **No difference was measured beyond the spread of one setting.** Two runs of
   the same combination differed by more than the two buffers did.
2. **Without the buffer the window shows one frame per scroll step.** About 64
   frames a second against 62.5 steps. With the buffer it drew more: the rows
   made past the edge also asked for frames.
3. **Moving the list is what costs.** While it scrolls, the client takes half
   to all of a core with either buffer, and one run of each fell behind its
   interval. Here the software renderer draws on the GUI thread.
4. **Not established:** a real display with the native renderer, and a slower
   computer.

## How to repeat

```text
python tests/measure_watchlist.py --emulator <build>/telemetry-demo-device.exe \
    --client <build>/telemetry-qt-client-checks.exe --output-dir <a new folder> [--seconds 15]
```

`--quick` runs one size and interval for 3 s, as a check that the runner works.
The scrolling comparison above was
`--rows 1024 --seconds 15 --scroll --repeat 2 --cache-buffer 320 --cache-buffer 0`,
and the still one the same without `--scroll` and `--repeat`.
Qt's `bin` folder must be on `PATH`, and `__COMPAT_LAYER` must not be set: the
checks run on the native platform.
