# Connection methods

How the program reaches a device, and how a new way of reaching one is added.
Decided on 11 November 2026 from the architecture and UX design reviews. Owner's
rules, in his words: each method has "its own interface, its own classes, and
that's it", the interfaces "just need a base class", and they may be specific to
a device — "if there is a base class, that does not matter".

## The rule

A connection method is one subclass of one base class, with its own settings form.
Adding a method adds its own files and one line in the method list. Nothing else in
the window, the session or the other methods changes. There is no registry, factory
or plugin manager.

## The classes

### In this program: `ConnectionMethod`

One base class, `app/connection/ConnectionMethod.hpp`, a `QObject` the window sees
through properties:

| Member | Meaning |
| --- | --- |
| `id` | Stable identifier, stored with a recent connection; never renamed |
| `title`, `description` | The method's row in the device list and on the start card ("TCP", "Network address and port") |
| `settingsForm` | The URL of the method's own QML form; empty for a method with no settings. The form gets the method itself as `method`, for what it offers beside its settings (the serial ports present), and, where it has a property `recent`, the connections of this method there were, for the word at a port who was there last |
| `defaults()` | The settings a new connection starts from; stored settings are laid over them |
| `problem(settings)` | Empty when the settings can connect, else what is missing, in words; depends on the settings alone |
| `label(settings)` | The target in the header and in Recent ("192.168.1.10:5577"), compared without regard to case; empty when the title names it, and then not repeated in Recent |
| `open(settings)` | Starts connecting; empty when accepted, else the reason in words. Called only while the session is idle and not waiting to recover a request with another device |
| `close()` | The connection open() started has ended: release what it took. Called once, on Disconnect, Cancel, a failure, or when the program closes |
| `deviceWindow`, `deviceWindowTitle` | Optional: a window of the method's own, offered in the Device menu while connected with it |
| `reopenRequested()` | Optional signal: what the method serves changed while connected. The window disconnects, the method closes, and the window opens it again with the same settings, keeping the method's window open |

The list is `app/connection/Methods.cpp`: a plain function that builds the methods in
order at start. A method that needs an extra Qt module (Serial Port, Serial Bus)
sits under its own CMake option, so a kit without the module still builds: the
Serial method under `TELEMETRY_CLIENT_SERIAL`, on by default.

Why a list and not self-registering objects: a linker drops object files of a
static library that nothing references, so a method could silently vanish
(general toolchain behaviour; not reproduced here). Why not Qt plugins: a
statically linked program needs a `Q_IMPORT_PLUGIN` per plugin in one place
anyway.

The emulated device is one of these methods. Its `open()` starts the device inside
the program and connects to it; when the connection ends it closes the device. It
comes back on the port of its first start: a request interrupted by Disconnect can
only be recovered with the same device, and the session recognises the device by
its address. Its `deviceWindow` is the settings window that chooses its model
(Rich, Basic or Large) and changes its inputs; a model chosen while connected
asks for `reopenRequested()`, so the device starts again serving it and the
program reads the new descriptor.

**Serial** (`app/connection/serial/`) is the third. Its settings are `port` and
`baud`; stored ones of a wrong kind are refused in words, never converted. On
Windows `com6` and `COM6` are one target; on Linux a path keeps its case. No
`port` at all means that nobody has given one: only then does the form offer the
one on USB. An empty `port` is a field the user cleared, and stays empty.

| Part | What it does |
| --- | --- |
| `SerialMethod`, `SerialSettings.qml` | The method and its form: the ports present with their descriptions, found again when the list opens, a typed one, and the usual or a typed baud rate |
| The SDK's `SerialPorts` | The list of the ports. Each look for them has a thread of its own, which nothing waits for; when a driver holds one, the next is let in after 5 seconds, then 10, 20 and so on |
| The SDK's `SerialTransport` | The port on a thread of its own: opening one can take seconds in a driver, and the window never waits for it. A driver that does not answer is given up after 8 seconds, and its port stays taken until it lets go. COBS frames, times from the baud rate, and every failure in a sentence |

Port, words and list were written here and are the SDK's since 27 December
2026, with their checks and the bench of ports the checks work on.

**A line keeps no connections apart.** TCP gives each connection a stream; a serial
line only goes on. Two things follow:

- After a break the device may still be sending values it was asked to push. Until a
  new connection has its session, frames of the Encoded protocol belong to the old one
  and are dropped. The SDK's transport does it, by `LinkTransport::Options::sharedLine`.
- A firmware built with an SDK before 1.1.0 takes a list of files from the start (LIST,
  cursor 0) for a new connection and drops the session it has. The Files panel sends the
  same request on every refresh, which ended the connection it ran on. So the SDK's
  transport asks for a later list from the second file on, and puts the first file, known from the
  connection's own list, back before the reply. A device whose first file changes while
  connected would show the old name until it reconnects; the SDK's devices keep their
  protocol files first. From SDK 1.1.0 on the second write of `session.bin` is the sign
  of a new connection, and a list may be asked for at any time.

**An interrupted request.** A connection mostly ends with a request in flight. The
window then says "Connection dropped" and offers *Reconnect* to that device first, in
the header and on the start card, and every other device beside it: a press on any of them
calls `ConnectionSession::giveUpRecovery()` before it connects. What connects by itself
(a method that asks to be opened again) does not, and gets the same device alone. What
became of the request is no matter of the next connection: every outcome is told as the
connection ends, and a write, a Command or a Service without an answer stands in Problems
with the device's name and address until that device is back and was read again, or it is
put away (telemetry-ux, *A change without an answer*).

A device that went in the middle of a recording is looked for by itself:
`ConnectionController` opens the method again with the settings of the connection
that broke off, whatever has been typed since, each time `ConnectionLook` says so.
That is `LookAgain` of the UX library, which a program of one's own has as
`TelemetrySession.reconnect`. A method knows nothing of it, but `open()` is called
for a port that is not there, so it says so at once or lets the transport find out;
it must not hold the window up. What a person sees is in
[HISTORY.md](HISTORY.md#when-the-connection-breaks-off).

### In the SDK: `Link` and `Framer`

The SDK has them since its steps 2 and 3; this is the review that proposed them.
Then the SDK had `TcpTransport` and `SerialTransport`, each with its own copy of
the same exchange logic (staging, one outstanding exchange, the request-identity
check, the timeouts, Descriptor discovery), and `ConnectionSession` held a
`TcpTransport` by its concrete type and connected only with
`connectTcpReference(host, port)`. The architecture review proposed:

- **`Link`** (Qt): one subclass per medium — TCP, UART, UDP, and later anything
  else. `open()` (asynchronous; the subclass holds its own settings), `close()`,
  `write(unit)`, `maxUnit()` (0 for a byte stream, N for messages of at most N
  bytes), `transferTimeMs(bytes)` (baud or bus airtime, a poll period; 0 by
  default), `peer()` ("tcp:10.0.0.5:502", "serial:COM3"); signals `opened`,
  `received`, `failed`.
- **`Framer`** (Qt-free, so a microcontroller can reuse it): `encode`, `feed`
  returning *need more* / *ready* / *skip* / *invalid*, `frame`, `release`,
  `reset(maxUnit)`. Implementations: the TCP profile's own framing, COBS, one
  datagram per frame, and segmentation for message links.
- **`LinkTransport`**: the one class that composes a Link and a Framer and holds
  the exchange logic once. `TcpTransport` becomes TCP link + TCP-profile framer;
  `SerialTransport` becomes UART link + COBS.
- **`ConnectionSession::connect(std::unique_ptr<DeviceTransport>)`**, with
  `connectTcpReference` kept as a one-line wrapper. Recovery compares
  `peer()` instead of host and port.

A method in this program then builds its transport and hands it to the session:
"COBS over TCP" is a TCP link with the COBS framer, without a class of its own in
the SDK. New links and framers start in this program and move to the SDK when a
second program needs them: the SDK's module list and package configuration are
written out by hand, so adding a component there is not add-only.

## What the base does and does not assume

Checked against unusual links: CAN or CAN FD, USB HID or bulk, a link that needs a
handshake or a device selected first, a link with no notion of "connected".

- **Stream or message:** only `maxUnit()` tells them apart. COBS runs over either;
  one datagram per frame is enough when a unit holds the largest packet (UDP, USB
  bulk). On a shared bus foreign traffic is *skip*, dropped, not an error, and the
  framer decides that, so `LinkTransport` never asks what kind of link it has.
- **Segmentation:** a medium with its own (ISO-TP on CAN, a USB bulk transfer)
  uses it and reports a larger `maxUnit`. Otherwise a segmenting framer splits the
  packet (CAN 8 or 64 bytes, HID 64). A packet that cannot be encoded fails that
  request with a clear status.
- **Listing what is available** (serial ports, CAN interfaces): not in the base.
  The method offers it to its own form, e.g. `ports()` from `QSerialPortInfo`.
  Choosing a node, a unit id, a CAN identifier filter or a HID serial number is a
  setting of that method.
- **Handshake and readiness:** the link performs its handshake, device selection,
  bit rate or interface claim inside `open()` and reports `opened` only when
  usable. A link with no connection (UDP, CAN, raw HID) reports `opened` once its
  local setup is done. "Connected" in the program already means "the device's
  Descriptor was discovered", so no link has to prove a connection.
- **Loss:** on a link with no connection, loss shows only as a timeout. The
  request ends as *outcome unknown* and a new session generation starts, so a late
  reply carries the old session and is dropped by the existing check. Commands and
  writes are never retried by themselves.
- **Timeouts:** the exchange timeout is the user's setting plus
  `transferTimeMs(bytes)`; open and handshake timeouts belong to the link.
- **Half-duplex buses** fit already: there is only ever one outstanding exchange.
- **Not established:** several devices behind one link (a CAN bus), and traffic
  the device sends unasked.

## Modbus: an open question

"Modbus TCP" can mean two different things, and only one is a connection method:

1. **Telemetry carried inside Modbus** (a tunnel): a link that writes each unit
   into a request mailbox of registers and polls a reply mailbox, `maxUnit` 246
   bytes (123 registers, function 16), with a segmenting framer. This is a
   connection method like the others. Nothing on a device hosts it today; the
   mailbox layout, the function codes and the polling are a protocol still to be
   defined, on the device side first.
2. **A device's own Modbus register map** read and written as values: that is a
   different device model with its own schema, not the Telemetry Descriptor, so it
   is not a connection method and does not fit "subclasses only".

To decide before any Modbus work starts: which of the two is meant.

## How it looks

From the UX design review. The window is built only from the method list, so a new
method appears everywhere by itself.

- **Header:** a selector that shows the chosen connection's label ("TCP ·
  192.168.1.10:5577", "Emulated device") and **Connect**; nothing else.
  Connect is disabled until the settings are complete, and its tooltip names
  what is missing.
- **The selector opens a panel under the header**, not a dialog, so reconnecting
  stays one click. **Recent**: up to 8 successful connections of any method,
  newest first, with the method, what its device is called now (two boards of
  one kind with the signs of their IDs), the target and when it ended; a click selects and
  closes the panel, a second one at the same place, as of a double click, connects.
  **New connection**: the methods on the left, the chosen
  method's own form on the right; edits apply at once; Enter connects; Esc closes.
  Every row is a Tab stop, in the order they are read: Enter on a recent one
  connects, on a method goes into its form.
- **One row per method, not two pickers for link and framing.** The user knows
  the cable or address; the framing belongs to the firmware and rarely changes. A
  method row is a link with its usual framing; another framing, where a link
  offers one, is a field under the method's *More settings*. A combination people
  think of as one thing gets its own row ("Modbus TCP").
- **Fields:** TCP has Host (pasting `host:port` fills both) and Port (5577).
  Serial has Port (the detected ports with their description, editable) and Baud
  rate (115,200), with "8 data bits, no parity, 1 stop bit, no flow control" shown
  read-only because the other end must match. The only USB port present is filled in
  once, never over what the user typed. The emulated device has none.
- **First launch:** the emulated device is selected; after that, the last
  successful connection.
- **While connected:** Connect becomes Disconnect, the selector is disabled but
  readable, and its tooltip lists every setting. The method's own window (the
  emulated device's settings) is offered in the Device menu only while connected
  with that method.
- **Start card** (disconnected with nothing watched): while no project is open,
  **Open a project** first (recent projects, New, Open; see
  [Projects](PROJECTS.md#where-to-start)); with one open, its own connection
  first ("Used with bench-a"); then Recent, then one row per method with its
  description. A method without settings connects on click; any other opens the
  header panel on that method. The row of the device last tried says how
  connecting goes and stays marked when it failed, wherever the attempt was
  started; a device with no row marks none.
- **Errors** worded by kind, not by the library's text: "Nothing at
  10.50.0.12:5577", "COM3 is in use", "Not a Telemetry device"; the library's text
  goes into the tooltip and the Log. Serial words its own, the port's name first,
  because the header's chip shows only the start of a failure. TCP needs error kinds
  from the session; until then the library's text is shown.
- **While connecting** over a slow link, the header says how much of the device's
  description is in ("Connecting… 40 %") and the start card the same in KiB, once an
  attempt has taken a second.

**Recent entries** store the method id, its settings and when; the label is
computed by the method. An entry whose method this build does not have is shown
disabled, not deleted. A recent entry never connects by itself. Nothing secret is
stored.

## Step 2 in detail: links and framings in the SDK

The architecture review's plan of 11 November 2026. It was checked against the SDK's
`TcpTransport.cpp`, `SerialTransport.cpp` and `cmake/Modules.cmake`, and the Qt APIs
it relies on were checked in the Qt 6.8 documentation. Nothing has been built yet. The
move is mechanical: the logic of `TcpTransport::Impl` moves unchanged into
`LinkTransport`, the socket is reached through the `QIODevice` a link hands out, and the
TCP profile's `FrameReader` sits behind the `Framer` interface.

**Files**

| File | Component | Note |
| --- | --- | --- |
| `lib/integration/link/Framer.hpp` | new `link` (INTERFACE; client, resource_wire) | header-only and Qt-free; the package configuration is unchanged |
| `lib/integration/tcp/ProfileFramer.hpp` | `tcp_wire` (+ `link`) | compiled alone by the TCP stream qualification |
| `lib/integration/qt/Link.hpp`, `LinkTransport.hpp/.cpp` | `qt_transport` | AUTOMOC already on |
| `lib/integration/qt/TcpLink.hpp/.cpp` | `qt_tcp_transport` | |
| `TcpTransport.hpp/.cpp` | `qt_tcp_transport` | rewritten as a thin subclass, public API unchanged |

The `.pri` files and `tests/modules/run.py` follow: `link` joins the module list, and
the three new Qt headers join the list that portable modules must not contain.

**Shapes**

- **`link::Framer`**, shaped like `FrameReader`:
  - `maxFrameBytes()`;
  - `encode(packet, out)`, which by default copies, because the TCP profile adds no
    bytes;
  - `feed(in)`, which returns *need more*, *ready* or *invalid* with the bytes consumed;
  - `frame()`, `release()`, `close()`;
  - `reset(expect, operation)` at a connection boundary;
  - `expect(expect, operation)`, which returns true by default.
- **`tcp::ProfileFramer`** owns today's 65568-byte buffer and forwards to `FrameReader`.
- **`qt::Link`**:
  - `QIODevice& device()`;
  - `open()`, `close()`, `quiescent()`, `peer()`;
  - signals `opened()` and `lost(reason)`.
  Reading stays *pull*: a push signal would lose the read-buffer bound and the
  32 × 4096-byte read budget with its rescheduling.
- **`TcpLink`**:
  - a `QTcpSocket` with `setTarget(host, port)` and a read buffer of 2 × 65568 bytes;
  - `open()` connects to the host, and `close()` aborts;
  - `quiescent()` means the socket is unconnected;
  - `lost()` comes from a disconnect or a socket error.
- **`LinkTransport : DeviceTransport`**:
  - built from a link, a framer and options (discovery timeout 60 s, medium name
    "TCP");
  - `open(discovery, session)` replaces the TCP-specific connect and passes straight to
    the Descriptor bootstrap;
  - the ReadMany and Batch capabilities.

  Kept unchanged inside it:
  - the generation guard;
  - the deferred failure;
  - draining what was received before failing;
  - the write budget;
  - the Encoded peek, which is protocol work and stays out of the framer.

  Error texts use the medium name, so they stay byte-identical ("TCP exchange timed
  out"). `close()` sets the phase to closed before closing the link, so a synchronous
  disconnect during the abort is ignored.
- **`TcpTransport final : LinkTransport`**: same public API. The UX TCP Inspector
  uses it directly.
- `DeviceTransport` is not touched in this step; step 3 adds `open()` and the
  capabilities with defaults.
- **Timers:** the code keeps `QTimer::singleShot` with a context object; on the
  Qt 6.12 floor `QChronoTimer` is available, and moving to it is a modernization
  step, not a requirement.

**Serial, as it was planned.** The code showed five differences, and the serial step adds
`Link::transferTimeMs()`, a "ReadMany required" discovery and a COBS framer:
- the COBS endpoint fuses port and framing;
- a 5 ms service timer;
- a timeout from the baud rate;
- a 180 s discovery;
- a resynchronising zero byte at open, and a short write counted as a failed frame.

Not established: whether the COBS short-write and resynchronisation behaviour may
change, and what the serial error texts become.

**Proof of no change in behaviour**

- **Unchanged and passing with the same counts:**
  - in the SDK: qt_transport, qt_batch, qt_read_many, tcp_stream, source_style, and
    the serial Inspector and ReadMany builds;
  - in UX: the TCP Inspector against the demo server's fragment, delay, close-after and
    drop controls, under AddressSanitizer too, and qt_connection;
  - here: `tests/run_all.py`, including the interrupted-request check.
- **New, `tests/link_transport/`:**
  - **Framer, without Qt:** the same frames and consumed counts as `FrameReader` —
    whole, split at every byte, and two in one chunk. Also: `expect()` refused mid-frame,
    a bad first byte, an oversized frame, *invalid* after `close()`, a clean `reset()`,
    and `encode()` as the identity.
  - **LinkTransport over a fake link** (a `QIODevice` with controllable write acceptance
    and read timing):
    - discovery with replies split at every byte, plus unsolicited bytes and a
      trailing byte;
    - writes accepted 0 then 1 byte at a time: accepted once, after the last byte;
    - a stale request id that does not stop the timer;
    - end of stream with a complete reply buffered: the reply comes first;
    - nothing signalled after `close()`, and quiescence after it;
    - the discovery timeout.
  - **Equivalence:** one in-process `QTcpServer` scenario that records every signal
    with its arguments, built against the base revision and against the change. The
    two traces must be identical.

## Steps, one pull request each

| # | Where | Step |
| --- | --- | --- |
| 1 | program | `ConnectionMethod`, the TCP and emulated-device methods, the method list; the selector, its panel, the start card and Recent built from it; the Device menu's method window |
| 2 | SDK | `Link`, `Framer`, `LinkTransport`; `TcpTransport` rebuilt from them with no change in behaviour |
| 3 | SDK | Discovery and the ReadMany/Batch capabilities on the transport base; `ConnectionSession::connect(transport)`; recovery by `peer()` |
| 4 | SDK + program | `SerialTransport` as UART link + COBS; the Serial method with port listing. Done; the method has a link and a transport of its own, as above |
| 5 | program | Error kinds and their wording, per method. Done for Serial |
| 6 | SDK + program | COBS over TCP; then UDP, with a test relay that drops, reorders, duplicates and delays datagrams |
| 7 | SDK + program | Giving up a recovery on purpose, for a device that will not come back: `giveUpRecovery()`, at every *Connect* a person presses, and so for an interrupted read as well. Done |
| — | — | Modbus after the question above is answered |
