// The words of "Your own Qt program", for every state its models name. MIT.
//
// ProgramSource, ProgramMaker, ProgramNeeds and OwnPrograms say what is by a fixed name with its
// facts; what a person reads of it stands here and nowhere else. A state without words, and words
// for a state that is none, fail tests/program/WindowCheck.cpp.
//
// What is said has the form { title, text, bad, actions }: what is wrong, what stays as it is and
// what to do, whether it is an error, and the buttons, each { act, text }.
// Design: doc/OWN_PROGRAM_WINDOW.md.

var page = "https://github.com/shpegun60/telemetry-ux/blob/main/doc/YourDeviceIn15Minutes.md"
var sdkPages = "https://github.com/shpegun60/telemetry-sdk/blob/main/doc/"
var downloads = {
    python: "https://www.python.org/downloads/",
    qt: "https://www.qt.io/download-qt-installer-oss",
    ux: "https://github.com/shpegun60/telemetry-ux/releases"
}
// Where in the page each link leads.
var places = {
    whole: "", button: "#a-value-a-write-a-command", arrays: "#4-what-is-ready", into: "#a-project-that-is-there-already",
    widgets: "#a-program-without-qml", give: "#given-to-others", only: "#any-firmware-or-only-one", git: "#the-libraries-inside-your-repository"
}

function nativePath(path) {
    return Qt.platform.os === "windows" ? String(path).replace(/\//g, "\\") : String(path)
}
function lastPart(path) { return String(path).replace(/[\\/]+$/, "").split(/[\\/]/).pop() }
function descriptionFile() { return nativePath("device/descriptor.bin") }
// "A, B and C".
function together(names) {
    return names.length < 2 ? names.join("") : qsTr("%1 and %2").arg(names.slice(0, -1).join(", ")).arg(names[names.length - 1])
}
function counted(fields, commands, services) {
    const parts = [fields === 1 ? qsTr("1 Field") : qsTr("%L1 Fields").arg(fields)]
    if (commands > 0)
        parts.push(commands === 1 ? qsTr("1 Command") : qsTr("%L1 Commands").arg(commands))
    if (services > 0)
        parts.push(services === 1 ? qsTr("1 Service") : qsTr("%L1 Services").arg(services))
    return qsTr("%1.").arg(together(parts))
}

// --- The device above both tabs ---------------------------------------------------------------

const otherFile = () => qsTr("Open a descriptor.bin…")

function header(source, mine) {
    switch (source.state) {
    case "device": {
        const where = !source.place ? "" : source.overSerial ? qsTr("on %1").arg(source.place) : qsTr("at %1").arg(source.place)
        const how = where.length > 0 ? qsTr("connected %1").arg(where) : qsTr("connected")
        return { title: source.name || qsTr("A device without a name"),
                 text: (source.firmware ? qsTr("Firmware %1, %2.").arg(source.firmware).arg(how)
                        : where.length > 0 ? qsTr("Connected %1.").arg(where) : qsTr("Connected."))
                       + " " + counted(source.fieldCount, source.commandCount, source.serviceCount),
                 button: qsTr("Use a saved descriptor.bin…"), act: "file" }
    }
    case "file":
        return { title: source.name || qsTr("A device without a name"),
                 text: qsTr("From the file %1 of %2.").arg(lastPart(source.file)).arg(Qt.formatDate(source.fileDate, Qt.locale(), Locale.LongFormat))
                       + " " + counted(source.fieldCount, source.commandCount, source.serviceCount),
                 button: source.canUseDevice ? qsTr("Use the connected device") : qsTr("Use another descriptor.bin…"),
                 act: source.canUseDevice ? "device" : "file" }
    case "not-a-description":
        return Object.assign(notDescribed(source.why) || { title: "", text: "" }, source.canUseDevice ? { button: qsTr("Use the connected device"), act: "device" }
                                                                            : { button: otherFile(), act: "file" })
    case "undescribed":
        return { title: qsTr("This device does not describe itself"),
                 text: qsTr("It answers, but has no file /telemetry/descriptor.bin, so no program can be made for it."),
                 button: otherFile(), act: "file" }
    case "none":
        return { title: qsTr("No device is connected"),
                 text: mine ? qsTr("Connect one in the main window to compare your programs with it, or open the file descriptor.bin you saved from it.")
                            : qsTr("Connect one in the main window, or open the file descriptor.bin you saved from it. Without either, the program is made for a training thermostat that runs on this computer."),
                 button: otherFile(), act: "file" }
    }
    return null
}
// Why a file is no description.
function notDescribed(why) {
    switch (why) {
    case "not-one":
        return { title: qsTr("This file is not a device's descriptor.bin"), text: qsTr("Choose the file descriptor.bin that was saved from a device.") }
    case "damaged":
        return { title: qsTr("This descriptor.bin is not whole"), text: qsTr("Save it from the device once more, or choose another one.") }
    case "newer":
        return { title: qsTr("This descriptor.bin is newer than this client"), text: qsTr("A newer Telemetry client reads it. Or choose another one.") }
    case "older":
        return { title: qsTr("This descriptor.bin is of an older form"), text: qsTr("Programs are not made from it any more. Give the device newer firmware and save the file again, or choose another one.") }
    case "unread":
        return { title: qsTr("This file could not be read"), text: qsTr("It may be gone, or you may not open it. Choose it again, or another one.") }
    }
    return null
}
// "firmware 1.4.0", or what stands for it where nobody knows its number.
function onlyFirmware(firmware) { return firmware ? qsTr("Only firmware %1").arg(firmware) : qsTr("Only this firmware") }

// --- What is in the way of a new program ------------------------------------------------------

function libraryName(library) {
    switch (library) {
    case "Telemetry": return qsTr("Telemetry SDK") // untranslated: a CMake package's name
    case "TelemetryUX": return qsTr("Telemetry UX") // untranslated: a CMake package's name
    case "Qt6": return qsTr("Qt 6.12") // untranslated: a CMake package's name
    case "Qt6SerialPort": return qsTr("Qt Serial Port") // untranslated: a CMake package's name
    case "Qt6CanvasPainter": return qsTr("Qt Canvas Painter") // untranslated: a CMake package's name
    case "cmake": return qsTr("CMake")
    case "ninja": return qsTr("Ninja")
    case "compiler": return qsTr("the compiler")
    case "sdk": return qsTr("Telemetry SDK")
    case "ux": return qsTr("Telemetry UX")
    }
    return library
}
function badName(p) {
    switch (p.why) {
    case "empty": return qsTr("Enter a name.")
    case "digit": return qsTr("%1 begins with a digit.").arg(p.name)
    case "letters": return qsTr("Only Latin letters, digits, - and _ are possible, and a letter comes first.")
    case "long": return qsTr("64 characters are the most.")
    case "windows": return qsTr("%1 is a name Windows keeps for a device.").arg(p.name)
    }
    return ""
}
function badFolder(p) {
    switch (p.why) {
    case "empty": return qsTr("Choose a folder for the program.")
    case "relative": return qsTr("Its path begins with a drive: C:\\Projects.")
    case "network": return qsTr("Qt's tools do not build on a network path. Choose one on a drive of this computer.")
    case "characters": return qsTr("Its path has %1, which CMake or Windows takes for something else.").arg(p.part)
    case "reserved": return qsTr("%1 is a name Windows keeps for itself.").arg(p.part)
    case "drive": return qsTr("There is no drive %1 now.").arg(p.part)
    }
    return ""
}
// One of ProgramMaker.problems, or of the reasons why --here did nothing.
function problem(p) {
    const use = p.propose ? [{ act: "propose", text: qsTr("Use %1").arg(nativePath(p.propose)) }] : []
    const look = [{ act: "look", text: qsTr("Look again") }]
    switch (p.state) {
    case "no-connection":
        return { title: qsTr("Choose at least one"), text: qsTr("Without a network or a serial port the program reaches no device."), actions: [] }
    case "bad-name":
        return { title: "", text: badName(p), actions: use }
    case "name-taken":
        return { title: (p.by === "cmake" ? qsTr("%1 is a name CMake keeps for itself") : p.by === "qt" ? qsTr("%1 is a name Qt keeps for itself")
                                          : qsTr("%1 is a name Telemetry keeps for itself")).arg(p.name),
                 text: qsTr("A program called so does not build."), actions: use }
    case "folder-there":
        return { title: p.count === 1 ? qsTr("%1 is there already, with 1 file in it").arg(nativePath(p.folder))
                      : p.count >= 1000 ? qsTr("%1 is there already, with 1000 files or more in it").arg(nativePath(p.folder))
                      : qsTr("%1 is there already, with %L2 files in it").arg(nativePath(p.folder)).arg(p.count),
                 text: p.program ? qsTr("They stay as they are. Choose another name, or add the folder if it is a program of yours.")
                                 : qsTr("They stay as they are. Choose another name or another folder."),
                 actions: p.program ? use.concat([{ act: "add", text: qsTr("Add it to your programs") }]) : use }
    case "folder-letters":
        return { title: qsTr("Qt does not find a folder called %1").arg(p.part), text: qsTr("Its own tool takes only plain Latin letters. A space is fine."), actions: use }
    case "not-permitted":
        return { title: qsTr("You may not create files in %1").arg(nativePath(p.folder)), text: qsTr("Choose another folder."),
                 actions: [{ act: "browse", text: qsTr("Browse…") }] }
    case "disk-full":
        return { title: qsTr("The disk %1 is full").arg(p.disk), text: qsTr("Make some room on it, or choose a folder on another disk."),
                 actions: [{ act: "browse", text: qsTr("Browse…") }] }
    case "not-a-description":
        return Object.assign(notDescribed(p.why) || { title: "", text: "" }, { actions: [{ act: "file", text: otherFile() }] })
    case "no-such-field":
        return { title: qsTr("This device does not have %1").arg(together((p.paths || []).slice(0, 3))),
                 text: qsTr("Take it out of the Watchlist, or connect the device that has it."), actions: [] }
    case "too-many-fields":
        return p.option === "--plot"
            ? { title: qsTr("%L1 curves are the most").arg(p.most), text: qsTr("Untick %L1 in the column Plot.").arg(p.count - p.most), actions: [] }
            : { title: qsTr("%L1 Fields are the most that get a place of their own").arg(p.most),
                text: qsTr("Untick %L1 of them; they stand in the list beside the plot.").arg(p.count - p.most), actions: [] }
    case "no-library":
        return { title: qsTr("%1 was not found").arg(libraryName(p.library)),
                 text: p.folder ? qsTr("It was looked for in %1. Nothing was created.").arg(nativePath(p.folder)) : qsTr("Nothing was created."), actions: look }
    case "library-older":
        return { title: p.found ? qsTr("%1 %2 is too old").arg(libraryName(p.library)).arg(p.found) : qsTr("%1 is too old").arg(libraryName(p.library)),
                 text: qsTr("%1 or newer is needed. Nothing was created.").arg(p.needed), actions: look }
    case "library-without-serial":
        return { title: qsTr("The libraries were installed without the serial port"),
                 text: qsTr("Untick Serial port, or install them once more with it."), actions: look }
    case "already-there":
        return { title: qsTr("CMakeUserPresets.json is there already"), text: qsTr("It stays as it is. Open the program in Qt Creator."), actions: [] }
    case "not-a-program":
        return { title: qsTr("%1 is no Qt program").arg(nativePath(p.folder)), text: qsTr("It has no CMakeLists.txt. Nothing was added."),
                 actions: [{ act: "add-other", text: qsTr("Choose another folder…") }] }
    case "folder-not-possible":
        return { title: p.why === "empty" ? "" : qsTr("No program can be made in this folder"), text: badFolder(p), actions: [{ act: "browse", text: qsTr("Browse…") }] }
    case "refused":
        return { title: qsTr("The program cannot be made so"), text: p.detail || qsTr("Choose otherwise, and look at The same by hand."), actions: [] }
    case "failed":
        return { title: qsTr("The files could not be written"), text: qsTr("The system said: %1.").arg(String(p.reason || p.detail || "").replace(/\.$/, "")), actions: look }
    case "no-answer":
        return { title: qsTr("Python gave no answer"), text: p.reason ? qsTr("It said: %1. Nothing was created.").arg(String(p.reason).replace(/\.$/, "")) : qsTr("Nothing was created."),
                 actions: look }
    }
    return null
}
// create() did not make it: why, and what became of the folder. The second only where it was looked at.
function notCreated(state, facts, name) {
    const why = problem(Object.assign({ about: "" }, facts, { state: state }))
    const left = facts.left === undefined ? ""
        : facts.left.length === 0 ? qsTr("The unfinished folder %1 was removed; nothing else was touched.").arg(name)
        : qsTr("%1 could not be removed; nothing else was touched.").arg(together(facts.left.map(nativePath)))
    const first = state === "failed" || state === "bad-name" || why.title.length === 0 ? why.text : qsTr("%1.").arg(why.title)
    return { title: qsTr("%1 was not created").arg(name), text: left.length > 0 ? first + " " + left : first + (first === why.text ? "" : " " + why.text), bad: true, actions: [] }
}

// --- What each Field becomes ------------------------------------------------------------------

function field(row) {
    const unit = row.unit || ""
    switch (row.becomes) {
    case "number": return unit ? qsTr("number, in %1").arg(unit) : qsTr("number")
    case "slider": return (unit ? qsTr("slider %1 to %2 %3, on release").arg(row.low).arg(row.high).arg(unit)
                                : qsTr("slider %1 to %2, on release").arg(row.low).arg(row.high))
    case "entry": return unit ? qsTr("number to type in, in %1").arg(unit) : qsTr("number to type in")
    case "check": return qsTr("check box")
    case "list": return qsTr("list: %1").arg((row.names || []).join(", "))
    case "word": return (row.names || []).length > 0 ? qsTr("word: %1").arg(row.names.join(", ")) : qsTr("word: true or false")
    case "line": return qsTr("in the list")
    case "curve": return qsTr("only on the plot")
    case "nothing":
        switch (row.why) {
        case "array": return row.count === 1 ? qsTr("not taken: 1 number") : qsTr("not taken: %L1 numbers").arg(row.count)
        case "absent": return qsTr("not taken: this device does not have it")
        case "command":
        case "service": return qsTr("not taken: it is called, not read")
        }
        return qsTr("not taken")
    }
    return ""
}
// For who hears it: "motor/Target, slider from 0 to 3000 rpm".
function fieldSpoken(row) {
    const said = row.becomes === "slider" ? qsTr("slider from %1 to %2 %3").arg(row.low).arg(row.high).arg(row.unit || "").trim() : field(row)
    return said.length > 0 ? qsTr("%1, %2").arg(row.path).arg(said) : row.path
}
// "In C++ the group signals is written signals_, for signals is a word of Qt."
function inCpp(names) {
    const ofQt = ["signals", "slots", "emit", "foreach", "forever"]
    return Object.keys(names).map(name => (ofQt.indexOf(name) >= 0
        ? qsTr("In C++ the group %1 is written %2, for %1 is a word of Qt.") : qsTr("In C++ %1 is written %2: C++ does not take it as it is.")).arg(name).arg(names[name])).join("\n")
}

// --- What the computer needs ------------------------------------------------------------------

function needName(row) {
    return row.key === "python" ? qsTr("Python") : row.key === "qt" ? qsTr("Qt %1").arg(row.needed || "6.12") : qsTr("Telemetry UX %1").arg(row.needed || "1.8")
}
function need(row) {
    const page = { act: "page", text: qsTr("Download page") }
    const buttons = row.key !== "python" ? [page, { act: "folder", text: qsTr("Its folder…") }]
        : Qt.platform.os === "windows" ? [{ act: "python", text: qsTr("Set it up…") }] : [page]
    const nothing = row.chosen ? " " + qsTr("Nothing fit is in %1.").arg(nativePath(row.chosen)) : ""
    const minor = String(row.version || "").split(".").slice(0, 2).join(".")
    const at = what => row.folder ? qsTr("%1, in %2").arg(what).arg(nativePath(row.folder)) : what
    const lacks = together((row.lacks || []).map(libraryName))
    switch (row.state) {
    case "there":
        return { text: row.key === "python" ? minor : row.key === "qt" ? at(qsTr("%1 for %2").arg(row.version).arg(row.kit || qsTr("MinGW"))) : at(row.version), actions: [] }
    case "missing":
        return { text: (row.key === "python" ? qsTr("Not found. %1 or newer is enough. You are asked before anything is installed.").arg(row.needed || "3.10")
                        : row.key === "qt" ? qsTr("Not found. In the Qt installer choose Qt 6.12 for MinGW, with Qt Serial Port and Qt Canvas Painter. MSVC has not been tried.")
                        : qsTr("Not found. After Qt: unpack its archive and start Install.bat in it, once. It takes about 3 minutes.")) + nothing, actions: buttons }
    case "old":
        return { text: (row.key === "python" ? qsTr("Only %1 is here; it takes %2 or newer. You are asked before anything is installed, and %1 stays.").arg(minor).arg(row.needed || "3.10")
                        : row.key === "qt" ? qsTr("Only %1 is here. In the Qt installer add Qt 6.12 for MinGW, with Qt Serial Port and Qt Canvas Painter; %1 stays.").arg(row.version)
                        : qsTr("Only %1 is here. Unpack the new archive beside it and start Install.bat in it, once. The programs you have build with the new one too.").arg(row.version)) + nothing,
                 actions: buttons }
    case "parts":
        return { text: (row.key === "ux" ? qsTr("Not whole: %1 is missing in %2. Start Install.bat once more.").arg(lacks).arg(nativePath(row.folder || ""))
                        : qsTr("%1 is here without %2. Add it in the Qt installer.").arg(row.version).arg(lacks)) + nothing, actions: buttons }
    }
    return null
}
function libraries(needs) {
    const ux = needs.rows.find(row => row.key === "ux") || {}, qt = needs.rows.find(row => row.key === "qt") || {}
    if (!needs.known)
        return needs.slow ? qsTr("Looking for them; a drive does not answer yet…") : qsTr("Looking for them…")
    switch (ux.state) {
    case "missing": return qsTr("not found yet, see above")
    case "old": return qsTr("too old, see above")
    case "parts": return qsTr("not whole, see above")
    }
    return qt.state === "there" ? qsTr("Telemetry UX %1 and Qt %2, on this computer").arg(ux.version).arg(qt.version)
                                : qsTr("Telemetry UX %1; Qt is missing, see above").arg(ux.version)
}

// --- Your programs ----------------------------------------------------------------------------

// The row's line: its mark (warn, bad, good or none) and its words.
function program(row, source) {
    const now = source.firmware
    if (row.said === "updated" && row.state === "agrees")
        return { mark: "good", text: now ? qsTr("Updated to firmware %1").arg(now) : qsTr("Updated to this device") }
    switch (row.state) {
    case "checking": return { mark: "", text: row.slow ? qsTr("Its drive does not answer yet…") : qsTr("Looking…") }
    case "agrees": return { mark: "good", text: now ? qsTr("Agrees with firmware %1").arg(now) : qsTr("Agrees with this device") }
    case "changed": {
        const what = row.changeCount === 1 ? qsTr("1 change") : qsTr("%L1 changes").arg(row.changeCount)
        return { mark: "warn", text: row.firmware ? qsTr("%1 since firmware %2").arg(what).arg(row.firmware)
                                   : now ? qsTr("%1 in firmware %2").arg(what).arg(now) : qsTr("%1 in this device").arg(what) }
    }
    case "any": return { mark: "", text: source.state === "none" ? qsTr("For any firmware") : qsTr("For any firmware: nothing to update") }
    case "other": return { mark: "", text: row.device ? qsTr("For another device: %1").arg(row.device) : qsTr("For another device") }
    case "not-connected":
        return { mark: "", text: row.firmware && row.device ? qsTr("For firmware %1 of %2").arg(row.firmware).arg(row.device)
                               : row.firmware ? qsTr("For firmware %1").arg(row.firmware) : row.device ? qsTr("For one firmware of %1").arg(row.device) : qsTr("For only one firmware") }
    case "gone": return { mark: "bad", text: qsTr("The folder is not there") }
    case "not-a-program": return { mark: "bad", text: qsTr("No Qt program any more") }
    case "no-telemetry": return { mark: "", text: qsTr("Nothing of a device in it yet") }
    case "unreadable": return { mark: "warn", text: qsTr("%1 is not a description").arg(nativePath(row.description || "device/descriptor.bin")) }
    }
    return null
}
// What stands first in an opened row.
function programLead(row, source) {
    if (row.said === "updated" && row.state === "agrees")
        return qsTr("Close %1 if it runs. Build it in the same folder as before: only there the build shows each place to look at, with file and line.").arg(row.name)
    switch (row.state) {
    case "any": return row.said.length > 0 ? "" : qsTr("Its own window says which values a device does not have. Show the unit beside each number: a changed unit is seen only there.")
    case "other":
        return (row.total > 0 ? (row.common === 1 ? qsTr("Only %L1 of its %L2 names is in %3.") : qsTr("Only %L1 of its %L2 names are in %3."))
                                    .arg(row.common).arg(row.total).arg(source.name || qsTr("this device")) + " " : "")
             + (row.device ? qsTr("Connect %1 to compare.").arg(row.device) : qsTr("Connect its device to compare."))
    case "not-connected": return qsTr("Connect the device to compare, or open the file descriptor.bin you saved from it.")
    case "gone": return qsTr("It was moved or renamed, or it is on a drive that is not connected.")
    case "not-a-program": return qsTr("Its CMakeLists.txt is gone. Put it back, or take the program off the list.")
    case "no-telemetry": return qsTr("Its CMakeLists.txt has nothing of Telemetry. A few lines give it a value of the device.")
    case "unreadable": return source.state === "device" || source.state === "file" ? "" : qsTr("Connect the device it is for: Update then puts the right one there.")
    case "checking": return row.slow ? qsTr("Nothing else waits for it.") : ""
    }
    return ""
}
function updating(row, source) {
    const file = nativePath(row.description || "device/descriptor.bin")
    if (row.state === "unreadable")
        return qsTr("Puts the description of this device there, and changes no other file; you can undo it. Then build it again.")
    return qsTr("Replaces %1 and no other file; you can undo it.").arg(file) + " "
         + qsTr("The program refuses %1 now; updated and built again, it refuses %2.")
               .arg(source.firmware ? qsTr("firmware %1").arg(source.firmware) : qsTr("this device")).arg(row.firmware || qsTr("the one it was made for"))
}
function changing(only, row) {
    const file = nativePath(row.description || "device/descriptor.bin")
    return only ? qsTr("Nothing has changed yet. This puts %1 into the program and changes no other file, and it can be undone. Then build it again.").arg(file)
                : qsTr("Nothing has changed yet. This deletes %1 and no other file, and it can be undone. C++ written for only this firmware stops building.").arg(file)
}
// What was just done, with Undo beside it.
function done(row) {
    switch (row.said) {
    case "updated": return ""
    case "works-with-any": return qsTr("Works with any firmware now. Build it again.")
    case "works-with-only": return row.firmware ? qsTr("Works with only firmware %1 now. Build it again.").arg(row.firmware) : qsTr("Works with only this firmware now. Build it again.")
    case "undone": return qsTr("As it was before. Build it again.")
    case "presets-created": return qsTr("CMakeUserPresets.json is created. Open the program in Qt Creator.")
    }
    return null
}
function undoing(undo) {
    switch (undo) {
    case "update": return qsTr("Undo the update")
    case "any":
    case "only": return qsTr("Undo the change")
    }
    return ""
}
// Why it was not done. Nothing was changed then.
function failed(what, row) {
    const file = nativePath(row.description || "device/descriptor.bin")
    const again = { act: "again", text: qsTr("Try again") }, folder = { act: "show", text: qsTr("Show in folder") }
    const nothing = qsTr("Nothing was changed.")
    const title = what.what === "presets" ? qsTr("CMakeUserPresets.json was not created")
        : what.what === "undo" ? qsTr("%1 could not be put back").arg(file)
        : what.what === "change" && (what.only !== undefined ? what.only : !row.only) ? qsTr("%1 could not be put there").arg(file)
        : what.what === "change" ? qsTr("%1 could not be deleted").arg(file) : qsTr("%1 could not be replaced").arg(file)
    const said = (text, actions) => ({ title: title, text: text + " " + nothing, bad: true, actions: actions })
    switch (what.state) {
    case "read-only": return said(qsTr("It is read-only. Clear that in its Properties, then try again."), [again, folder])
    case "not-permitted": return said(qsTr("You may not write there. Ask who looks after the folder, or copy the program to one of yours."), [again, folder])
    case "disk-full": return said(qsTr("The disk is full. Make some room, then try again."), [again, folder])
    case "gone": return said(qsTr("The folder is not there any more."), [again])
    case "other-device": return said(what.device ? qsTr("This program is for another device than %1.").arg(what.device) : qsTr("This program is for another device."), [])
    case "changed-since": return said(qsTr("Somebody else has changed it since."), [folder])
    case "failed": return said(what.reason ? qsTr("The system said: %1.").arg(String(what.reason).replace(/\.$/, "")) : qsTr("The system gave no reason."), [again, folder])
    }
    const script = problem(Object.assign({ about: "" }, what))
    return script ? said(script.title.length > 0 ? qsTr("%1.").arg(script.title) + " " + script.text : script.text, [again]) : null
}
// What became of "Add a program…" and "Find it…"; nothing to say of those that went well.
function answer(said) {
    const other = [{ act: "add-other", text: qsTr("Choose another folder…") }]
    switch (said.state) {
    case "added":
    case "moved":
    case "there-already": return {}
    case "not-a-program": return problem({ state: "not-a-program", folder: said.folder })
    case "gone": return { title: qsTr("%1 is not there").arg(nativePath(said.folder)), text: qsTr("Nothing was added."), actions: other }
    }
    return null
}
