# The window "Your own Qt program" (PW-1)

It makes a Qt program for the device that is connected, with the Fields of the Watchlist and a plot in its window, and shows later which of one's
programs need an update after a new firmware. The program is the person's: a project of a few files over the Telemetry libraries, which knows
nothing of this client. Drawn with three end users and decided by the owner on 26 December 2026; built for client 1.5.0 on UX 1.8.0 and SDK 1.4.0.

Everything it does can be done without it. The link *The same by hand* says how, with whole paths and the choices of the window in the commands.

## What it writes, and what it never does

It writes three things and no other:

| What | When |
| --- | --- |
| a new folder with the program | *Create*, once; whole or not at all |
| `device\descriptor.bin` of a program in the list | after *Update*, *Change it* or *Undo* |
| `CMakeUserPresets.json`, where a program has none | after *Create it*: it holds the folders of this computer and stands outside git |

It never runs git, a build or the program, never changes a variable of the environment, and never disconnects by itself. Before the window was
opened it asks no disk and starts no script.

## Who does what

| Part | What it does |
| --- | --- |
| `create_project.py` of UX | makes the program, and with `--plan` says beforehand what it would make and everything in the way ([its options and answers](https://github.com/shpegun60/telemetry-ux/blob/main/doc/ProjectStarter.md)). The client carries it along |
| `ProgramSource` | the device above both tabs: the one connected, or a file `descriptor.bin` |
| `ProgramMaker` | the choices of *New program*, the script's answer 0.3 s after the last of them, and *Create* |
| `ProgramNeeds` | looks for Python, Qt, the libraries and Qt Creator, and opens the last |
| `OwnPrograms` | the list: each program against the device, *Update*, *Works with*, *Undo* |
| `OwnProgramWindow.qml` and the QML beside it | shows it, and asks. **It decides nothing** |
| `Words.js` | the words of every state. The models say a state by a fixed name with its facts, never in words |
| `ByHand.js` | the lines of the three sheets |

Disk, scripts and other programs are asked in threads of their own: a share that does not answer leaves the keys alive, and the window says
"Checking the location…".

## The words

Every message says what is wrong, what stays as it is and what to press. A state without words and words without a state fail
`telemetry-own-program-window-checks`. *Program*, never *project*: that word is the client's own file. *Works with any firmware* or *only
firmware 1.4.0*, the same on both tabs; it is the description that is compared, not the number.

The last column of the changes comes from UX (`descriptionRows()`), and so does the table, `TelemetryChangesTable`: what it says of the build is
true of what the build prints.

## Where it starts

*Your own Qt program…* in the menu Device and in the command palette; *A Qt program of your own instead…* in New project; the menu of
`descriptor.bin` in Files, its tab's menu, and a button over the Descriptor view. From a file the header shows that file when no device is connected.

## Keys

- It opens with the keys in Name, or on the first program that has changes. Enter in Name or Folder creates; on a button it is that button. An Enter
  still held down from the menu does nothing.
- Ctrl+Tab, Ctrl+PgUp and Ctrl+PgDn change the tab. Esc puts a question or a sheet away, else it closes the window, and what was typed
  stays until the client is closed; while files are being made it does nothing.
- The list is one stop of Tab: Up and Down take a program, Right or Enter opens it, Left closes it, Delete takes it off the list and nothing more.
- A table with more than 12 Fields is one stop too: Up and Down take a row, Left and Right one of its two boxes, Space ticks it.
- When a button goes away the keys go to the next thing to do. A question that deletes something has them on the safe answer.

## Decided

- Any firmware is chosen at first, then what was chosen last.
- *Works with* changes only after a button, and can be undone, also after the window was closed.
- Python, Qt and the libraries stand in one list, all at once, and the list is gone when nothing is missing.
- Qt Creator covers the window, and with it the word that a device talks to one program at a time. So wherever it is opened while the
  client holds the device, the window asks first.
- Git submodules are a line by hand and not a button.

**Left out of the first version:** arrays as pictures and Commands as buttons (the table says so and leads to the page); choosing in the table
what a Field becomes; telling outside this window that a program has fallen behind.

## Checks

| Check | What it holds |
| --- | --- |
| `telemetry-own-program-window-checks` | every state with its words and what its buttons ask for, the list, the keys, 520, 880 and 1200 px with a larger font; over stand-ins of the models. `--pictures <dir>` keeps a picture of each |
| `telemetry-qt-client-checks --own-program-check` | in the client's window: the ways in, nothing before the first opening, the window follows the Watchlist, the Plot and the connection, Qt Creator through a stand-in |
| `telemetry-qt-client-checks --own-program-build-check` | once from end to end with the real script and an emulated device: created, built, started, connected; the firmware changed, refused, updated, built, connected |
| the models' own | `tests/program/`: what may be written, bytes and times of every other file, *Undo*, what the computer has, a disk that does not answer |

By hand, once: Qt Creator opens the program and offers the preset by the name the window says; a computer without Qt.
