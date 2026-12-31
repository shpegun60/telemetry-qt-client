// The steps of the three sheets, each { words, lines, letGo }: what a person types to do the same
// without the window, to give a program to others, and to have a value of the device in a Qt program
// that is there already. Whole paths, and the choices of the window in them. They follow the page
// "Your device in 15 minutes" of telemetry-ux; tests/program/WindowCheck.cpp holds them to it. MIT.

function forward(path) { return String(path).replace(/\\/g, "/") }
function quoted(path) { return /\s/.test(path) ? '"' + path + '"' : path }
function version(full, least) { return full ? full.split(".").slice(0, 2).join(".") : least }

// `now` has the window's own: windows, folder, name, target, linked, link {method, host, port, baud},
// fromDevice, field, command (create_project.py's line, or empty), python (it is there), and what ProgramNeeds found: qt, compiler,
// cmake, ninja, sdk, ux, sdkVersion, uxVersion, codegen.
function native(now, path) { return now.windows ? String(path).replace(/\//g, "\\") : String(path) }
function change(now, folder) { return (now.windows ? "cd /d " : "cd ") + quoted(native(now, folder)) } // untranslated: a command
// Qt, the compiler, CMake and Ninja on the path, for this one Command Prompt.
function paths(now) {
    const qt = now.qt ? native(now, now.qt + "/bin") : ""
    return [[qt, now.compiler], [now.cmake, now.ninja]].map(group => group.filter(folder => !!folder)).filter(group => group.length > 0)
        .map(group => now.windows ? "set PATH=" + group.join(";") + ";%PATH%" : "export PATH=" + group.map(quoted).join(":") + ":$PATH").join("\n") // untranslated: commands
}
function fetching(now) {
    const link = now.link
    const way = link.method === "serial" ? "--link serial --device " + link.port + " --baud " + link.baud // untranslated: options
              : link.host ? "--link tcp --host " + link.host + " --port " + link.port : "" // untranslated: options
    return way.length === 0 ? "" : "python " + quoted(native(now, now.codegen)) + " fetch " + way + " --identity --output descriptor.bin" // untranslated: a command
}

function making(now) {
    const steps = [{ words: qsTr("Open a Command Prompt where the program shall be, and tell it where Qt is."), lines: change(now, now.folder) + "\n" + paths(now) }]
    if (now.fromDevice)
        steps.push(fetching(now).length > 0
            ? { words: qsTr("Disconnect here, for a device talks to one program at a time. Then save its file descriptor.bin. If python is not found, type py in its place."),
                lines: fetching(now), letGo: true }
            : { words: qsTr("Save the device's file descriptor.bin into this folder: in the main window under Files, in its menu, Download…"), lines: "" })
    // The script gives the line: without an answer of it there is none to type.
    steps.push({ words: now.command.length > 0 ? qsTr("Make the program. The Fields, the plot and writing are as chosen in this window.")
                      : now.python ? qsTr("Make the program. Its command stands here once the window says what each Field becomes.")
                      : qsTr("Make the program. Its command stands here once Python is there: the list in the window says how."), lines: now.command })
    steps.push({ words: qsTr("Build it and start it. Type the word \"here\" exactly so: it is a name."),
                 lines: ["cd " + now.name, "cmake --preset here", "cmake --build --preset here", native(now, "build/" + now.target)].join("\n") }) // untranslated: commands
    return steps
}
function giving(now) {
    const give = native(now, "build-release/give"), program = now.target + ".exe" // untranslated: the name of a file
    return [
        { words: qsTr("Open a Command Prompt in the folder of the program, and tell it where Qt is."), lines: change(now, now.folder) + "\n" + paths(now) },
        { words: qsTr("Build it for others."), lines: "cmake --preset here -B build-release -DCMAKE_BUILD_TYPE=Release\ncmake --build build-release" }, // untranslated: commands
        { words: qsTr("Put all it needs into one folder."),
          lines: ["mkdir " + give, "copy " + native(now, "build-release/" + program) + " " + give, // untranslated: commands
                  "windeployqt --skip-plugin-types qmltooling --qmldir . --qmlimport " + quoted(native(now, now.ux + "/lib/qml")) + " " // untranslated: a command
                  + native(now, "build-release/give/" + program)].join("\n") },
        { words: qsTr("Give them the folder %1, about 140 MB. A double click on %2 starts it; they need no Qt.").arg(give).arg(program), lines: "" }]
}
const inCMake = () => qsTr("In CMakeLists.txt: the first two after find_package(Qt6 …), the last at the end. MyProgram stands for the name of yours.")
function where(folders) {
    const known = folders.filter(folder => !!folder)
    return known.length === 0 ? "" : "list(APPEND CMAKE_PREFIX_PATH " + known.map(folder => '"' + forward(folder) + '"').join(" ") + ")\n" // untranslated: a line of CMake
}
function intoQuick(now) {
    const link = now.link, serial = link.method === "serial", part = serial ? "qml_serial" : "qml"
    const code = serial
        ? 'TelemetrySession {\n    id: device\n    link: SerialLink {\n        portName: "%1"; baudRate: %2\n    }\n' // untranslated: QML
        : 'TelemetrySession {\n    id: device\n    host: "%1"; port: %2\n' // untranslated: QML
    return [
        { words: inCMake(), lines: where([now.sdk, now.ux]) + "find_package(TelemetryUX " + version(now.uxVersion, "1.8") + " CONFIG REQUIRED COMPONENTS " + part // untranslated: CMake
                                   + ")\ntarget_link_libraries(MyProgram PRIVATE TelemetryUX::" + part + ")" }, // untranslated: CMake
        { words: qsTr("On top of Main.qml."), lines: serial ? "import Telemetry\nimport Telemetry.Serial" : "import Telemetry" }, // untranslated: QML
        { words: qsTr("In its window: the device, a value, and a line that shows it. It connects again by itself."),
          lines: code.arg(serial ? link.port : link.host || "127.0.0.1").arg(serial ? link.baud : link.port || 5577)
                 + '    autoConnect: true\n    reconnectInterval: 2000\n}\nTelemetryField {\n    id: value\n    session: device; path: "%1"\n}\n'.arg(now.field) // untranslated: QML
                 + 'Label {\n    text: device.connected\n          ? value.text + " " + value.unit\n          : device.problem\n}' }] // untranslated: QML
}
function intoWidgets(now) {
    const link = now.link, serial = link.method === "serial"
    const connecting = serial
        ? ('    if (!device.ready() && !device.connecting()) {\n        auto serial = std::make_unique<telemetry::integration::qt::SerialTransport>();\n' // untranslated: C++
           + '        serial->setTarget("%1", %2);\n        device.connectTransport(std::move(serial));\n    }\n').arg(link.port).arg(link.baud) // untranslated: C++
        : '    if (!device.ready() && !device.connecting())\n        device.connectTcpReference("%1", %2);\n'.arg(link.host || "127.0.0.1").arg(link.port || 5577) // untranslated: C++
    return [
        { words: inCMake(), lines: where([now.sdk]) + "find_package(Telemetry " + version(now.sdkVersion, "1.4") + " CONFIG REQUIRED COMPONENTS qt_connection" // untranslated: CMake
                                   + (serial ? " qt_serial_transport" : "") + ")\ntarget_link_libraries(MyProgram PRIVATE Telemetry::qt_connection" // untranslated: CMake
                                   + (serial ? " Telemetry::qt_serial_transport" : "") + ")" }, // untranslated: CMake
        { words: qsTr("In mainwindow.h: the first line on top, the second in the class."),
          lines: "#include <integration/qt/ConnectionSession.hpp>\n\ntelemetry::integration::qt::ConnectionSession device;" }, // untranslated: C++
        { words: qsTr("On top of mainwindow.cpp."),
          lines: "#include <QLabel>\n#include <QStatusBar>\n#include <QTimer>" + (serial ? "\n#include <integration/qt/SerialTransport.hpp>" : "") }, // untranslated: C++
        { words: qsTr("At the end of its constructor. It connects again by itself."),
          lines: "auto *value = new QLabel(this);\nstatusBar()->addPermanentWidget(value);\nauto *timer = new QTimer(this);\n" // untranslated: C++
                 + "connect(timer, &QTimer::timeout, this, [this, value] {\n" + connecting // untranslated: C++
                 + '    device.endpoint("%1").read<double>(this, [value](const auto &now) {\n'.arg(now.field) // untranslated: C++
                 + "        value->setText(now ? QString::number(now.value(), 'f', 1) : now.problem());\n    });\n});\ntimer->start(500);" }] // untranslated: C++
}
function submodules(now) {
    const from = "https://github.com/shpegun60/"
    return ["git submodule add " + from + "telemetry-sdk third-party/telemetry-sdk", // untranslated: commands
            "git -C third-party/telemetry-sdk checkout v" + (now.sdkVersion || "1.5.0"), // untranslated: commands
            "git submodule add " + from + "telemetry-ux third-party/telemetry-ux", // untranslated: commands
            "git -C third-party/telemetry-ux checkout v" + (now.uxVersion || "1.12.0"), // untranslated: commands
            "git submodule add " + from + "cobs third-party/cobs"].join("\n") // untranslated: commands
}
