# RD-1: one reader per connection for every window that shows values

Architect's design, 12 December 2026. ROADMAP RD-1, split out of DB-1. The
owner, the same day: "there will be a dashboard in our client, so we have to
think how it will look and what the logic of subscriptions and polling will
be", then "do everything but the dashboard for now", and of this part: "the
shared reading of the device for all windows - this can be done, if the word
dashboard is taken away". Not built yet; the slices are in §6.

Read from telemetry-ux at 4850a8e (DT-1) and telemetry-sdk at ce0e012 (MB-1e).

## 1. Today

Two windows read the device on their own, through two seams in UX:

| Reader | Seam | What it reads | When |
| --- | --- | --- | --- |
| The Watchlist (`DynamicWatchlist`) | `WatchlistSource` | its rows: whole scalar Fields pushed (SUB-1, as many as `subscribe.bin` takes, in row order), the rest by ReadMany, a struct's or array's members by one FieldRead or one Batch | every interval while started; once on Read |
| The Device tree's values (`EndpointPreviews`, Values: on) | `EndpointPreviewSource` | the rows on screen, by ReadMany or a Batch | while Values is on |

The Plot draws the Watchlist's readings (`WatchTraces`), the Trend the recorded
ones, Details reads once on Read. A value the Plot should draw has to be a
Watchlist row first. The device keeps one push subscription per session, so a
second window asking for its own would replace the first's.

Some sharing is there already (found on 13 December 2026, after this design
was written): the Device tree's previews skip a Field the Watchlist holds
whole and show the Watchlist's readings of it (`EndpointPreviewSource.watched`,
filled from the Watchlist's whole-Field keys in `QtConnectionBinding`, and
`EndpointPreviews::ingest`). So the device is not asked twice for a Field
both windows show whole. What is still read twice is a struct or array Field
the Watchlist holds some values of - the Watchlist reads those values, the
Device tree the whole Field - and the Device tree's previews then keep their
own pace. This makes RD-1b smaller than §6 says, and leaves RD-1c - the Plot's
own curves - as the part a user sees; the slices are to be weighed again
before RD-1a is built.

## 2. The decision

**One reader per connection, in UX.** Every window that shows values tells the
reader what it shows and how often; the reader makes one plan for the device
and hands every window its values.

- **In UX, not in the SDK.** The two readers and their seams are UX's, and so
  are the samples, the pace and the Plot's traces. The SDK keeps what it owns:
  the session, ReadMany, Batch and the one push subscription
  (`ConnectionSession`). A host outside UX that needs shared reading later (a
  gateway) is the time to move the planner down; nothing here blocks it.
- **Over the existing seams.** The reader takes `WatchlistSource` (which already
  carries ReadMany, member reads, Batch and the watch); the Device tree's
  `EndpointPreviewSource` becomes a client of the reader rather than a second
  path to the session.

## 3. What a window asks: an interest

A window holds one interest and changes it as it changes:

- **What:** the Fields it shows, and for a struct or an array the members.
- **How often:** its period (the Watchlist's interval; the Device tree's
  preview pace), or once.
- **Seen:** whether it is on screen now. A window that is not seen gets nothing
  read for it - except where it says it must keep reading: the Watchlist while
  it records (a recording does not stop when its dock is hidden).
- **In what order it cares:** its rows in order, for the push's room.

## 4. The plan the reader makes

- **Each Field at the fastest pace asked.** A Field shown by several seen
  interests is read at the shortest of their periods, and only once each time.
- **The push first.** The union's whole scalar Fields go into the one push
  subscription, within `subscribe.bin`'s limits (items, the room of the largest
  push, the modes, the shortest period): the Fields asked fastest first, then
  those of the window that asked first, then row order. The rest are polled.
  When an interest changes, the watch is made again only if its set or its
  period changes.
- **Polling by deadline.** The reader ticks at the shortest period asked. Each
  tick reads the Fields whose time has come (their last reading plus their
  period), packed into ReadMany, member reads and Batches as the Watchlist packs
  them today. A tick due while a cycle still runs is skipped, as today.
- **Nothing for nobody.** A Field no seen interest asks for is not read; when
  no interest is left, the reader stops and ends the watch.
- **Writes stay the window's.** A write and its read-back are the writing
  window's own, as today; the reading it brings goes to every interest that
  shows the Field.

## 5. What each window gets

- Every reading, stamped as today (`WatchSample`: when this PC received it,
  pushed or polled), goes to every interest that holds the Field.
- Each window's pace counts its own Fields: the Watchlist's status line ("push:
  N fields at X Hz · polled: M") stays true for the Watchlist when the Device
  tree shares the reading.
- With one window nothing changes for the user or the device. With the
  Watchlist and the Device tree's values both showing a Field, the device
  answers one set of requests instead of two.

## 6. Slices

1. **RD-1a: the reader, the Watchlist as its first client.** The planner moves
   out of `DynamicWatchlist` into the reader; the Watchlist holds an interest.
   Its reads, pushes and pace stay exactly as today (the dynamic_watchlist,
   WatchLook and client push checks unchanged), and the reader's own checks
   cover the plan: the fastest pace wins, a Field read once per tick, the
   push's order, nothing read for an unseen window, the reader stopping.
2. **RD-1b: the Device tree's values through the reader.** Its seam becomes an
   interest. Checked on the emulator by the device's request counter: the
   Watchlist and the Device tree on the same Fields cost the device one set of
   requests.
3. **RD-1c: the Plot's own curves.** A curve that is not a Watchlist row is read
   for the Plot's interest at the Plot's pace, so a value no longer has to be
   added to the Watchlist to be drawn.

A dashboard (DB-1) becomes one more interest when the owner settles it.

### 6a. The slices weighed again (13 December 2026)

With the sharing of §1 in place, moving the planner out of `DynamicWatchlist`
(RD-1a as written) changes nothing a user or the device sees, and it is the
riskiest step: the Watchlist's reads, pushes and pace are some 1,500 lines
of one class. The order becomes:

1. **RD-1a (was RD-1c): the Plot's own curves.** The provider gets a second
   `DynamicWatchlist` over the same `WatchlistSource`, its rows the plotted
   values the Watchlist does not hold, with push off (the device's one push
   subscription stays the Watchlist's) and polling at the Watchlist's interval
   while the Plot is shown. Its frames feed the Plot's traces as the
   Watchlist's do. A value added to the Watchlist leaves the Plot's own rows,
   one taken out of the Watchlist but still plotted joins them, so no value is
   read by both. The Plot's "+ Value" and a drop on the Plot then plot without
   adding Watchlist rows; Add to Watchlist stays one step away.
   *Built 13 December 2026 (UX #202).* As built, the Plot's rows read
   whenever the Watchlist does - Read once, Start, Stop, its interval and its
   Individual choice - whether the Plot is shown or not; stopping a hidden
   Plot's reads waits for Q2.
2. **RD-1b: a struct's values read once.** The Device tree's preview of a
   struct or array Field the Watchlist holds values of is built from those
   values when they cover the Field, else read as now.
3. **RD-1c: one planner**, the original RD-1a, only if a third reader (the
   dashboard) needs it.

## 7. Open, for the owner

None blocks RD-1a. Two points only matter from RD-1b:

- **Q1.** Should the Device tree's values keep their own slower pace when the
  Watchlist reads the same Field faster? The design says no: a Field is read at
  the fastest pace asked, and every window shows the newest reading.
- **Q2.** Should a hidden Plot keep reading its own curves? The design says no:
  only a recording keeps reading while hidden.
