# Create client code: the program with a window (CG-3) and the client's dialog (CG-4)

Design of 24 December 2026, for the plan's rows CG-1 to CG-4, **approved by the owner the same
day** with the three departures from the rows (section 13) and four conditions:

1. Python is installed only after an explicit "Y"; any other answer changes nothing.
2. There is one generator. Both windows only call it.
3. A compiler checks the code example of the finished screen in CI.
4. If writing is cut off halfway, the old files stay whole.

It comes in SDK 1.2.0, after the release of SDK 1.1.0. The pictures are in
[`evidence/client-code-2026-12-24`](evidence/client-code-2026-12-24);
[`cg34-sheet.png`](evidence/client-code-2026-12-24/cg34-sheet.png) shows both windows side by side.
They are of a mock, not of the program.

Skills used: `qt-development-skills:qt-ui-design` (below: **ui**) for structure, states,
keyboard and contrast; `frontend-design` (below: **fd**) for the look and the words. There is
no chart here, so `dataviz` was not used. Section 12 gives the check behind each decision.

**Measured** means tried on 24 December 2026 with today's `main` of the three repositories;
the rest is judgement.

## 1. The recommendation

1. **One window, everything in sight, no steps.** Two parts in reading order: which device,
   then what to make. The second run after a new firmware is: double click, Enter, Enter.
2. **The device introduces itself.** Once read, the form at the top gives way to the device's
   name, ID, firmware and what it holds. That is how the user knows it is the right one, and
   it is the one bold thing in the window.
3. **Every file is listed with what happens to it** - new, updated, the same, removed - under
   the full path, before the button can be pressed. The button says how many: `Create 9 files`.
4. **The finish is a beginning:** the include path to copy, and eleven lines that read this
   very device's first value. The lines were compiled against the real SDK.
5. **CG-4 is the same without the first part,** in the client's own style.
6. **Nothing of the user's is ever lost.** Files changed by hand are named first, and the
   user's version stays beside the new one as `Types.hpp.mine`.

## 2. The brief's questions

| Question | Answer | Why |
|---|---|---|
| One window or steps? | One window | Four choices fit in sight; steps would be paid for at every new firmware (ui: Performance Load, Jakob's Law) |
| Where is the focus at the start? | CG-3: the address, its text selected; empty at the very first start. CG-4: the main button | CG-4 opens with everything filled in |
| What does Enter do? | The one main action, wherever the focus is in a field: first `Read device`, then `Create 9 files`, then `Open folder` | Windows draws the frame of the default button, so the user sees what Enter will do |
| Several languages at once? | Yes, check boxes; C++ ticked at the first start | The generator can already do it. Unticking a language **removes** its files on the next run (measured), so the list says `removed` |
| What is remembered? | Section 7. In short: the last source for the program, the folder for the device, the language and namespace in the folder itself | `manifest.json` already holds them |
| The namespace? | From the device's name in safe letters, always visible and editable. Section 8 | A bad name is mended, not refused |
| Does the user see the content first? | A summary always, the whole table on a press of `Show them all` (CG-3). In CG-4 the Descriptor view is right behind the dialog | ui: Progressive Disclosure |
| A ten-line example? | Yes, plain text with `Copy code`. It only **reads**: an example never writes to a device and never calls a Command | Somebody's motor may be connected |

## 3. CG-3, the window

### Start ([`cg3-start.png`](evidence/client-code-2026-12-24/cg3-start.png)), 600 px wide at 100 %

```
+- Create client code --------------------------------------- _ [] X -+
|  Which device is the code for?                                      |
|  A device describes its own values and commands. From that          |
|  description this program makes code for a program of yours that    |
|  talks to the device. It is not code for the device's firmware.     |
|                                                                     |
|  (o) Network    ( ) Serial port    ( ) File on this computer        |
|  Address    [192.168.1.10          v]  Port [5577]  [[Read device]] |
|  -----------------------------------------------------------------  |
|  Language   [x] C++   [ ] TypeScript   [ ] JavaScript               |
|  Namespace  [               ]  comes from the device's name         |
|  Folder     [C:\Projects\motor\generated          ]  [Browse...]    |
|                                                                     |
|  Files                                                              |
|  | Every file is listed here with its folder before it is made.  |  |
|  | Read the device first.                                        |  |
|---------------------------------------------------------------------|
|                                          [ Create files ]  [ Close ]|
+---------------------------------------------------------------------+
```

The second line of the source changes with the choice above it:

- **Serial port:** `Port [COM3 v]`, `Baud rate [115200 v]`. The list names each port with its
  description; the only USB port is filled in, as in the client.
- **File on this computer:** `File [ ] [Browse...]`. A chosen file is read at once.

### Ready ([`cg3-ready.png`](evidence/client-code-2026-12-24/cg3-ready.png))

```
|  Motor drive                                     [ Another device ] |
|  MD-0042, firmware 1.4.2, read from 192.168.1.10:5577               |
|  72 Fields, 3 Commands and 1 Service                                |
|  in measure, device, signals, control and demo    [ Show them all ] |
|  -----------------------------------------------------------------  |
|  Language / Namespace [motor_drive] / Folder, as before             |
|  In C:\Projects\motor\generated\motor_drive                         |
|  | File                              | What happens               | |
|  | cpp\motor_drive\ClientBindings.hpp| new                        | |
|  | ...                               |                            | |
|  | manifest.json                     | new; the list of these ... | |
|---------------------------------------------------------------------|
|                                     [[ Create 9 files ]]  [ Close ] |
```

- At most five groups are named, then "and 7 more".
- `Show them all` opens CG-1's table in a second window: path, type, access, unit, range,
  step, default. Read-only; Esc closes it. No search, no export.
- A change of language, namespace or folder lists the files again after 300 ms without typing.
  The old list stays until then; the button waits.

### Done ([`cg3-done.png`](evidence/client-code-2026-12-24/cg3-done.png))

The whole page is replaced, the window keeps its size. In order: `9 files created` and where;
"Create them again when a new firmware changes what the device describes."; **What to do next**
with the include path and `Copy path`; the example and `Copy code`; one honest sentence about
the connection with `See the whole program`. Buttons: `Open folder` (main), `Back`, `Close`.

### Keyboard

| Key | What it does |
|---|---|
| Tab | In reading order: source, address, port, Read device, languages, namespace, folder, Browse, list, main button, Close |
| Enter | The main action; on another focused button, that button |
| Space | Ticks a language, presses a focused button |
| Esc | While reading: Cancel. Otherwise nothing: a window that closes on Esc loses what was typed |
| Alt+Down | Opens the list of recent addresses |

After a read the focus goes to `Create 9 files`, unless the user is already in another field.
An Enter still held down from the read is ignored: the key has to be released first.

### The look, within what ttk can do

ttk's own Windows theme, drawn by Windows itself; the pictures are real captures of it.

| Token | Value | Use |
|---|---|---|
| Page | `#ffffff` | The page; the button bar keeps the system's grey, as Windows' own dialogs do |
| Ink | `#1a1f24` | Text |
| Quiet | `#55606b` | Explanations; 6.4:1 on the page |
| Teal | `#0b6e62` | "Created" only, and the icon; the client's accent, dark enough for white (6.1:1) |
| Problem | `#a3231b` on `#fdf1ef` | 6.8:1 |
| Warning | `#8a5a00` on `#fff6e0` | 5.5:1 |

- Type: Segoe UI 10 pt for text, Semibold 14 pt for the one heading, Consolas 10 pt for paths
  and code. No other size except the 9 pt column titles.
- A message is a pale panel with a 4 px stripe and a heading in words, so colour is never alone.
- **Not possible in ttk, so not drawn:** a coloured main button (the frame of the default
  button marks it), a dark theme, rounded panels, placeholders in fields (a note stands beside
  the field instead).
- Tk 8.6 gives a screen reader nothing to read. For that the client's dialog and the command
  line are the way.

### Scaling: what has to be done in code

1. Tell Windows the program scales itself (`SetProcessDpiAwareness(1)`) before the first
   window, or the text is blurred.
2. Every distance is multiplied by `winfo_fpixels('1i') / 96`. Fonts are in points and follow.
3. **Set the Treeview's row height from the font.** ttk keeps 20 px, and at 150 % the letters
   are cut (measured).
4. A 1920 x 1080 screen at 200 % leaves about 490 px of height. The list of files gives way
   first, down to three rows with a scroll bar; then the empty Files part is not shown; then
   the explanation under the heading goes. The button bar never leaves the screen.

Looked at: 100 % and 150 % as Windows draws them. For 200 % the fonts and distances are right
but the check marks are still the 150 % ones, since no 200 % screen was there: to be looked at
once on a real one.

## 4. CG-4, the client's dialog

### Where it starts ([`cg4-where.png`](evidence/client-code-2026-12-24/cg4-where.png))

1. **Descriptor view:** a plain button `Create client code…` at the right end of the row with
   `Descriptor | Hex`. Plain, not accented: reading is what the view is for.
2. **Menu of `descriptor.bin`,** in Device files and in the project's files, after `Download…`:
   `Create client code…`. Greyed with the reason, as the menu's other items: "(not connected)".
3. The same item in the file tab's menu, which is also the way in a narrow view.

The Descriptor view at the three widths:

```
280 px                         420 px
+----------------------------+ +------------------------------------------+
|[Descriptor] Hex            | |[Descriptor] Hex     [Create client code…]|
|72 Fields · 3 Com… 22CA Copy| |72 Fields · 3 Commands · 1 …  22CA… Copy  |
|[Find by name or path     ] | |[Find by name or path        ]            |
|Name              Type      | |Name                 Type        Range    |
+----------------------------+ +------------------------------------------+
no button: the tab's menu       button from 24 em (320 px) up

1,200 px
+-------------------------------------------------------------------------+
|[Descriptor] Hex                                   [Create client code…] |
|72 Fields · 3 Commands · 1 Service · 18 types · fingerprint 22CA …  Copy |
+-------------------------------------------------------------------------+
```

### The dialog ([`cg4-ready.png`](evidence/client-code-2026-12-24/cg4-ready.png)), 560 px, 320 px at the least

```
420 px and up (labels beside)            320 px (labels above; cg4-narrow.png)
+--------------------------------------+ +------------------------------+
| Create client code                   | | Create client code           |
| Code for a program of yours that     | | Code for a program of yours  |
| talks to Motor drive, not for its    | | that talks to Motor drive,...|
| firmware. Create it again when a new | | Language                     |
| firmware changes what the device     | | [x] C++ [ ] TypeScript [ ] J…|
| describes.                           | | Namespace                    |
| Language  [x] C++ [ ] TypeScript ... | | [motor_drive ] for C++ only  |
| Namespace [motor_drive ] from the... | | Folder                       |
| Folder    [C:\Projects\...][Browse…] | | [C:\Projects\...] [Browse…]  |
| In C:\Projects\motor\generated\...   | | In C:\Projects\motor\...     |
| | File            | What happens   | | | | …\Codec.hpp      | new  | |
|           [Create 9 files] [Cancel]  | |    [Create 9 files] [Cancel] |
+--------------------------------------+ +------------------------------+
```

- Width as in New project: `Math.max(320, Math.min(560, window - 2 * groupSpacing))`; labels
  go above the fields under 30 em. Never higher than the window: the list scrolls first.
- All colours from `Theme`, all sizes from `Type`; the pictures use those two files and
  the `TelemetryDark` style unchanged.
- File names are cut on the left, never in the middle: the name's end tells them apart.
- Esc and `Cancel` close it. While files are being written neither does, for that moment.
- The client's own word for sending to a device is "Write", so files are **created** and
  **updated** here, never "written".

**Seen on the way, in the UX library:** the main button's focus frame cannot be seen. In
`TelemetryDark/Button.qml` the frame and the fill of an accented button are the same colour
(`#6fd4bf`); in `cg4-ready.png` the main button has the keyboard and nothing shows it. The
client's own `HeaderButton` already draws the frame 3 px outside. A disabled check box is not
dimmed either. Both concern every dialog, so they are a small fix of their own in UX.

## 5. The states and their words

One table for both windows; a cell says when a state belongs to one only. *Main* is the button
Enter presses.

### Reaching the device (CG-3)

| State | Heading | Words | What the user can do |
|---|---|---|---|
| Nothing chosen | Which device is the code for? | as in section 3 | *Read device*. Pressed with an empty address: "Enter the device's address, for example 192.168.1.10." under the field |
| Connecting | - | "Connecting to 192.168.1.10:5577..." and a moving bar after 0.4 s | `Cancel`, in the place of Read device |
| Reading | - | "Reading the device's description: 2.3 of 3.6 KB". Over 10 s also "about 40 s left" | `Cancel` |
| Busy | The device is busy with another program | "It answered at … and closed the connection at once: a device talks to one program at a time. Disconnect the other program, then press Read device. Or save the file telemetry/descriptor.bin from the Telemetry client and open it here." | *Read device*, `Open a file...` |
| No answer | No answer from 192.168.1.10 | "Is the device on, and on the same network as this computer? Check the address, then press Read device." | *Read device*, `Open a file...` |
| Nothing on that port | 192.168.1.10 is there, but nothing answers on port 5577 | "Check the port. The device's firmware may also not have started its server yet." | *Read device* |
| Unknown name | No device is called motor.local on this network | "Check the name, or type the device's address in numbers." | *Read device* |
| Not Telemetry | Something answers there, but it is not a Telemetry device | "Check the address and the port." Serial: "Check the port and the baud rate (115,200)." | *Read device* |
| No descriptor | This device does not describe itself | "It answers, but has no file /telemetry/descriptor.bin, so no code can be made for it. Its firmware has to serve one." | `See how`, which opens the SDK's page |
| Serial port taken | COM3 is in use by another program | "Close it there, then press Read device." | *Read device* |
| Serial port gone | There is no port COM3 now | "Is the device plugged in?" The list looks again every 2 s | *Read device* |
| Serial, silent | No answer on COM3 | "Is the device running, and at 115,200 baud?" | *Read device* |
| Stopped half way | The device stopped answering | "1.2 of 3.6 KB were read. Nothing was created." | *Read device* |

The serial words are the client's own (`PortWords.cpp`), so both programs say the same.

"Busy" is told from "not Telemetry" by what happens: connected and closed without one byte is
busy; bytes that are no reply are not Telemetry. A stranger's server may also close at once, so
the text says what was seen ("closed the connection at once") before what it means.

### The description

| State | Heading | Words | What the user can do |
|---|---|---|---|
| Newer | This device is newer than this program | "It describes itself in format 3.2; this program reads 3.1. Get the newer version of this program." CG-4: "…of the Telemetry client." | `Open the download page` |
| Older | This device's firmware is older than this program | "It describes itself in format 3.0; this program reads 3.1. Build the firmware with Telemetry SDK 1.0 or newer." | `Another device` |
| Not a descriptor (a file) | This file is not a device's description | "Choose the file descriptor.bin that was saved from a device." | `Open a file...` |
| Damaged | The description did not arrive whole | "Read the device again." A file: "Save it from the device again." | *Read device* |

Today a newer descriptor is answered with "header version/flags" and a foreign file with
"magic" (measured); both need words of their own in the generator.

### The folder

| State | Heading | Words | What the user can do |
|---|---|---|---|
| New | - | Rows: `new` | *Create 9 files* |
| A newer description of the same device | Motor drive has changed since this code was created | "3 values are new, 1 is gone." Rows: `updated`, `the same`, `new`, `removed` | *Update 9 files* |
| Nothing changed | This code is up to date | "All 9 files are here already and are the same." | *Open folder*. The next steps and the example are shown as after creating |
| Changed by hand (`cg4-changed.png`) | 2 files here were changed by hand | "The new files would replace them. Your versions are kept beside the new ones, with .mine added to the name, so nothing you wrote is lost. Or choose another folder." These rows come first: `updated; yours is kept as Types.hpp.mine` | `Update 9 files, keep mine`; the focus is on `Cancel` (CG-3: `Close`), so a stray Enter does nothing |
| Another device's files | This folder holds the code of another device | "Only 2 of its 40 names are in Motor drive. Use a folder of its own, or replace that code; it can be created again from the other device." | *Use motor_drive_2*, `Replace it` |
| A file of the user's in the way | A file of yours stands where the code goes | "cpp\motor_drive\Types.hpp was not created by this program. Move it, or choose another folder." | `Browse...` |
| No language ticked | - | Under the boxes: "Choose at least one language." | The button waits |
| Namespace not possible | - | Under the field: "2motor begins with a digit." / "int is a word of C++." / "Only Latin letters, digits and _ are possible." | `Use motor_drive` |

A second `.mine` never replaces the first: it becomes `.mine2`. `.mine` goes after `.hpp`, so
no compiler and no project that collects `*.hpp` picks the old copy up.

**Same device or another one?** The manifest does not say whose code it holds, and it should not
be told: two units with the same firmware get the same files today under one namespace, byte for byte. It does hold
every old path. If half of them or more are in the new description, it is the same device
changed; if fewer, another device. Either way the numbers are shown and nothing is lost.

### Creating

| State | Heading | Words | What the user can do |
|---|---|---|---|
| Disk full | The disk is full | "The code needs 0.5 MB and C: has 0.2 MB free. Nothing in the folder was changed." | *Create 9 files* again, `Browse...` |
| Not permitted | You may not create files in C:\Program Files | "Choose another folder. Nothing was changed." | `Browse...` |
| Held by another program | Another program is using this folder | "Often it is an editor or a terminal opened in it. Close it there, then press Update again. Nothing in the folder was changed." | *Update 9 files* |
| Anything else | The files could not be created | The system's own sentence, then "Nothing in the folder was changed." only when that was checked | *Create 9 files* again |
| Done (`cg3-done.png`, `cg4-done.png`) | 9 files created / 9 files updated | Section 3 | *Open folder*, `Back`, `Close` |

## 6. The first start

The `.bat` tries each Python it can find by **running** it and asking its version, never by
looking for the file: Windows puts a `python.exe` in the path that only opens the Store.

| State | Words |
|---|---|
| Everything is there | Nothing: the window opens |
| No Python (`cg3-no-python.png`) | "This program needs Python 3.10 or newer, and this computer has none. Install Python 3.13 now?" with where it comes from, its size, "for your user only: no administrator is asked, and no other program on this computer is changed", and what Y and N do |
| Python too old | "This computer has Python 3.8; this program needs 3.10 or newer. Install Python 3.13 beside it? Nothing that uses 3.8 changes." |
| No network | "Python could not be downloaded: www.python.org does not answer. Connect to the internet and start this file again, or install Python from a USB stick: any version from 3.10." |
| The download is not what it should be | "The downloaded file is not the one expected, so it was not started. Start this file again." |
| Installed | "Python is installed. Opening the program..." |
| Refused (N) | The console closes. Nothing was changed |

- A console question rather than a message box: the download's progress and a failure have to
  be shown somewhere, and a box without a window behind it can open under other windows.
- The python.org installer for the current user, with its own progress window; it does not
  touch the path. A fixed version, checked by its SHA-256 before it is started. The size in
  the text ("about 30 MB") is to be taken from the version chosen.

**Serial needs `pyserial`.** Recommended: ship it with the program - it is one small file of
pure Python under a free licence, and Python loads it straight from a zip file (tried with
pyserial 3.5: 86 KB, and it listed the ports). Then Python
itself is the only thing ever downloaded, no environment has to be made, and "a package is
missing" cannot happen. This differs from row CG-3 (question 1). If the row stays as it is, the window
asks only when `Serial port` is chosen for the first time:

> **Serial ports need one small addition** - "pyserial is downloaded into this program's own
> folder. Your Python stays as it is." `Get it`. Without a network: "It could not be
> downloaded. Connect to the internet and press Get it again. A device on the network and a
> file work without it."

**In the client** (`cg4-no-python.png`): "**Python is needed to create the code.** The code is
made by a small Python program that comes with this client. It needs Python 3.10 or newer, and
this computer has none. Set up Python asks before it installs anything; this window goes on when
it is done." `Set up Python…` starts the same `.bat`; when it ends, the dialog looks again by
itself. The choices above stay usable meanwhile.

## 7. What is remembered

| What | For whom | Where |
|---|---|---|
| Kind of source, address and port, serial port and baud rate, last file; the last eight addresses in the list | the program (CG-3) | a file in the user's application data |
| The folder chosen | the device, by its ID; without one, by its name | CG-3: the same file. CG-4: the open project, relative to it; without a project, the client's settings |
| Language, namespace | the folder | the `manifest.json` that is there anyway |
| Language for a folder that is new | the program | as the source |

- **The first folder offered:** CG-4 `generated` in the open project's folder (row CG-4). CG-3,
  and CG-4 without a project: the last folder used for any device; at the very first start
  `Documents\Telemetry code`.
- Relative to the project matters: a project copied with Save as would otherwise update the
  files of the original.
- Options set from the command line (`--wire-editing`, `--structural-metadata`) stand in the
  manifest too and are kept. Otherwise an update from the window would remove their files.
- Nothing connects by itself at the start; no password or key is asked, so none is kept.

## 8. The folder and the namespace

Both come from the device's name written in safe letters: small Latin letters, digits and `_`.

| The device's name | Folder and namespace |
|---|---|
| Motor drive | `motor_drive` |
| 3-phase meter | `device_3_phase_meter` |
| Двигун насоса | `dvyhun_nasosa` |
| int / Telemetry | `int_api` / `telemetry_api` (words that are taken) |
| 電機 (letters without a rule) | `device_api` |
| no name | `device_api`, and the note: "The device gives no name. Choose one for the code." |

- Cyrillic follows the official Ukrainian romanisation, with the few letters other Cyrillic
  alphabets add. Today's generator would write `u414_u432_u438_…` (measured).
- **Why the folder too, not only the namespace.** Row CG-4 says "a folder of the device's
  name". GNU make, which STM32CubeIDE builds with, cannot use a folder with a space (the
  path is cut in two), and make on Windows did not find a file in `Двигун\` either; `g++` alone
  took both (measured with GNU make 4.4.1 and GCC 15.2). The device's real name is still shown in the window.
- `::` in the namespace is allowed (`acme::motor`); the folder does not follow a typed
  namespace, so a rename never moves the files.
- The files stand in `<chosen folder>\motor_drive`. If the chosen folder itself holds this
  program's `manifest.json`, it is that folder: no `motor_drive\motor_drive`.
- A file from the disk has no name inside. An `identity.bin` beside it gives the name; else the
  file's own name, unless that is `descriptor`.

One rule in one place: the generator makes the name, both windows ask it.

## 9. The example on the finished screen

For the device in the pictures:

```cpp
#include <motor_drive/ClientBindings.hpp>
#include <cstdio>

// `device` is motor_drive::client::Device on your open connection.
const auto sent = device.read<"measure/Voltage">(
    [](const auto& result) noexcept {
        if (result.hasValue())
            std::printf("measure/Voltage = %g\n", result.value());
    });
if (!sent)
    std::puts("The request was not sent");
```

```js
import {bindDevice} from './js/handles.js';

// `client` is a DeviceClient on your open connection.
const device = bindDevice(client);
const voltage = await device.read('measure/Voltage');
if (voltage.value !== undefined)
    console.log('measure/Voltage =', voltage.value);
```

- Checked: the C++ was put into a small program with the real generated headers and compiled
  with GCC 15.2, `-std=c++20 -Wall -Wextra -Werror`. The JavaScript ran in Node with a stand-in
  for the client. TypeScript was not tried.
- **It has to be honest about the connection.** The generator makes no transport; the SDK's
  example needs about 60 lines for it. Hiding that would cost the user the first evening, so
  the screen says it and `See the whole program` opens the SDK's `static_client_tcp` example
  (for JavaScript, its web example).
- The value: the first Field that can be read and is one number, floating point before whole;
  else the first that can be read; with none, only the include and the comment. With CG-2 the
  unit follows the number when the device declares one.
- With two languages, `C++ | JavaScript` above the example switches it and the path.
- The text comes from the generator, not from the windows, and a check compiles what it gives
  for the test devices. An example nobody compiles goes stale.
- For TypeScript and JavaScript the windows always pass `--client-runtime`: without it there
  is no `device.read(...)`. It is not a choice in the window.

## 10. What the windows need from the generator

Not a second generator: the same script answers two questions more.

1. **A plan without writing** (`generate … --plan --json`): the state from section 5 by a fixed
   name, the namespace, the full target folder, every file with `new`, `updated`, `same`,
   `removed` or `changed by hand`, the summary, the example. Today `--check` stops at the first
   difference it refuses and names one changed file only (measured with two).
2. **`--keep-changed`:** the user's version is renamed to `.mine`, then the update goes on.
   Without it the refusal stays as it is today.
3. **Problems by name** (`descriptor-newer`, `folder-held`, …) with their facts. The windows
   put the words; one check compares the two sets with section 5.
4. **An update while an editor is open.** This is the most important point. Today the whole
   folder is renamed and replaced. On Windows that fails with "[WinError 5] Access is denied"
   as soon as any program holds something below it: an IDE watching `cpp`, a terminal standing
   there, one header open (all three measured; a watcher on the top folder alone does no harm,
   and nothing was damaged in any case). But the second run happens exactly while the IDE is
   open. So when the folder cannot be renamed, the files are to be replaced one by one, the old
   ones put back if one fails. "Another program is using this folder" is then left for a file
   that is really locked.

Reading a device needs LIST, STAT and READ only. It writes nothing to the device, not even
`session.bin`.

## 11. How to check it

- Every state of section 5 made without a device: a small server that closes at once, stays
  silent, answers with other bytes, stops half way; a descriptor with another version number;
  folders prepared for each case.
- The window opened, filled and captured on a private Windows desktop object: nothing appears on
  the user's screen and no input is taken from it. The mock was captured this way.
- 100, 150 and 200 % looked at, 1366 x 768 and 1920 x 1080 at 200 % for the height, a device
  name of 64 letters, a path of 200, 60 files in the list.
- The update with a watcher on `cpp`, with a terminal in it, with one header locked.
- The words of both windows compared with section 5.

## 12. Check -> decision

| Skill and check | Decision |
|---|---|
| ui 1, Performance Load, Hick's Law | One window, four choices, no wizard; three command-line options are not shown |
| ui 1, Progressive Disclosure | The device's summary in sight, the table on request |
| ui 1, Recognition Over Recall | Recent addresses, ports by name, language and namespace taken from the folder |
| ui 1, Wayfinding | The full target path stands over the list, before and after |
| ui 1, Error prevention; undo where possible | `.mine` copies in place of a question "overwrite?"; the focus on Cancel there |
| ui 1, one main action per group | One default or accented button in each state |
| ui 1, Peak-End Rule | The finish: a path and an example to copy, not "OK" |
| ui 1, Doherty Threshold; 1.1, over 1 s and over 10 s | Bar after 0.4 s, amount read, time left over 10 s, Cancel always |
| ui 1.1, motion must be functional | None but the progress bar |
| ui 1.2, body at least 16 px, three sizes | Three sizes kept. **Departed from:** the text is 10 pt (13.3 px), as in the client and one step over Windows' own 9 pt |
| ui 1.3, keyboard and visible focus | Tab order, Enter, Esc; found that the accented button's focus cannot be seen in UX |
| ui 1.4, role colours, never colour alone | `Theme` in CG-4; a heading in words with every tint |
| ui 1.5, text grows by a third | Buttons as wide as their text, labels go above when narrow; CG-4's texts through `qsTr` |
| ui 2, contrast 4.5:1 | All pairs computed, the lowest is 5.5:1 |
| ui 2, screen readers | CG-4 yes; Tk cannot, said in section 3 |
| fd, ground it in the subject | The bold element is the device's own name; the files are real ones, made by the generator |
| fd, one bold thing, the rest quiet | One heading size, one tint, no cards, no decoration; steps are not numbered |
| fd, an action keeps its name | Create client code, Create 9 files, 9 files created |
| fd, words from the user's side | "Description" in CG-3's texts, not "descriptor"; the file's name only where a file is meant |
| fd, failure gives direction | Each state has what to do next; none says only that it failed |
| fd, avoid the usual tells | No capitals for labels, no dots between facts in CG-3 (the client keeps its own "·" ), no arrows on buttons |

## 13. Where this differs from the rows: the owner said yes to all three

1. **`pyserial` is shipped with the program and not downloaded.** Row CG-3 said the `.bat`
   installs it into an environment of its own. Python is then the only thing ever downloaded,
   and two error states disappear.
2. **Files changed by hand are updated, and the user's versions are kept as `.mine`.** Row CG-4
   said only that they are not overwritten and are named. A bare refusal leaves the user to move
   files about by hand after every new firmware.
3. **The folder is in safe letters: `motor_drive`, `dvyhun_nasosa`, not the name as it is.**
   A space or a Cyrillic letter in the path stopped `make` on Windows.

Decided here without asking: one window, check boxes for the languages, Python from python.org
for the current user, the example never writes.

## 14. The pictures

| File | What it is |
|---|---|
| `cg34-sheet.png` | Both windows side by side |
| `cg3-no-python.png` | The `.bat`'s question, a real console |
| `cg3-start`, `-reading`, `-busy`, `-ready`, `-done` | Real tkinter at 150 % |
| `cg3-ready-at-100`, `-at-200`, `cg3-done-at-100`, `-at-200` | The same at the other scalings |
| `cg4-where` | The button and the menu item. The surroundings are redrawn and simpler than in the client |
| `cg4-no-python`, `-ready`, `-changed`, `-done`, `-narrow` | Qt Quick 6.12 with the UX library's `Theme`, `Type` and `TelemetryDark` |

The device "Motor drive" is invented; its description is that of the emulated device, so the
names, counts and files are what the generator really gives.
