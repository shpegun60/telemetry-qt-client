// The window "Your own Qt program" over stand-ins of its four models and of the connection: every
// state by hand, and what the window asked of them in `calls`. For tests/program/WindowCheck.cpp. MIT.
import QtQuick
import TelemetryClient

QtObject {
    id: bench
    required property var fieldRows
    required property var programRows
    property var calls: []
    function called(what) { calls = calls.concat([what]) }

    readonly property QtObject source: QtObject {
        property string state: "device"
        property string why: ""
        property string name: "Motor drive"
        property string firmware: "1.4.0"
        property int fieldCount: 14
        property int commandCount: 2
        property int serviceCount: 0
        property string file: ""
        property date fileDate: new Date(2026, 11, 14)
        property bool canUseDevice: false
        property bool linked: true
        property bool reading: false
        property var link: ({ method: "serial", port: "COM6", baud: 115200 })
        property string place: "COM6"
        property bool overSerial: true
        function useFile(file) { bench.called("useFile " + file) }
        function useDevice() { bench.called("useDevice") }
    }
    readonly property QtObject maker: QtObject {
        property bool active: false
        property string proposed: "MotorDrive"
        property string name: proposed
        readonly property bool nameTyped: name !== proposed
        property string folder: "C:\\Projects"
        readonly property string target: name.length > 0 ? folder + "\\" + name : ""
        property bool network: true
        property bool serialPort: true
        property bool onlyThisFirmware: false
        property bool allowWriting: true
        property bool examples: false
        property bool takeWatchlist: true
        property int watched: 5
        property var fields: bench.fieldRows
        property int leftOut: 0
        property int placedCount: 5
        property int mostPlaced: 12
        property int plottedCount: 2
        property int writable: 3
        property int commands: 2
        property int services: 0
        property var inCpp: ({})
        property var problems: []
        property var command: ["C:\\Client\\own-program\\tools\\create_project.py", "--target", "qt-device", "--name", "MotorDrive", "--output", "MotorDrive",
                               "--libraries", "C:\\Telemetry", "--description", "descriptor.bin", "--connection", "network", "serial", "--serial-port", "COM6",
                               "--fields", "motor/Speed", "motor/Target", "motor/Mode", "motor/Enabled", "motor/Temperature", "--plot", "motor/Speed", "motor/Target", "--allow-writing"]
        property bool planning: false
        property bool slow: false
        property bool canCreate: true
        property bool busy: false
        property string state: ""
        property var facts: ({})
        signal changed()
        function useProposedName() { bench.called("useProposedName") }
        function chooseFolder(folder) { bench.called("chooseFolder " + folder) }
        function setPlaced(path, on) { bench.called("setPlaced " + path + " " + on) }
        function setPlotted(path, on) { bench.called("setPlotted " + path + " " + on) }
        function takeProposal(at) { bench.called("takeProposal " + at) }
        function planAgain() { bench.called("planAgain") }
        function create() { bench.called("create"); return true }
        function again() { bench.called("again"); state = ""; facts = ({}) }
        function commandLine(words) { return words.join(" ") }
    }
    readonly property QtObject needs: QtObject {
        property var rows: [{ key: "python", state: "there", version: "3.13.1", needed: "3.10" },
                            { key: "qt", state: "there", version: "6.12.0", needed: "6.12", folder: "C:\\Qt", kit: "MinGW" },
                            { key: "ux", state: "there", version: "1.8.0", needed: "1.8", folder: "C:\\Telemetry" }]
        property bool known: true
        property int missingCount: 0
        readonly property bool complete: known && missingCount === 0
        property bool looking: false
        property bool slow: false
        property string creator: "C:\\Qt\\Tools\\QtCreator\\bin\\qtcreator.exe"
        property bool serial: true
        property bool settingUp: false
        property string python: "C:\\Python313\\python.exe"
        property string qtFolder: "C:\\Qt\\6.12.0\\mingw_64"
        property string compilerFolder: "C:\\Qt\\Tools\\mingw1510_64\\bin"
        property string cmakeFolder: "C:\\Qt\\Tools\\CMake_64\\bin"
        property string ninjaFolder: "C:\\Qt\\Tools\\Ninja"
        property string librariesFolder: "C:\\Telemetry"
        property string sdkFolder: "C:\\Telemetry\\sdk"
        property string uxFolder: "C:\\Telemetry\\ux"
        property string qtVersion: "6.12.0"
        property string sdkVersion: "1.4.0"
        property string uxVersion: "1.8.0"
        property string codegenFolder: "C:\\Client\\own-program\\tools\\telemetry_codegen"
        signal changed()
        signal opened(string what, string folder, bool done)
        function lookAgain() { bench.called("lookAgain") }
        function choose(key, folder) { bench.called("choose " + key + " " + folder) }
        function setUpPython() { bench.called("setUpPython"); return true }
        function openInCreator(folder) { bench.called("openInCreator " + folder); opened("creator", folder, true) }
        function showFolder(folder) { bench.called("showFolder " + folder); opened("folder", folder, true) }
    }
    readonly property QtObject controller: QtObject {
        function closeConnection() { bench.called("disconnect"); bench.source.linked = false }
    }
    readonly property OwnProgramWindow window: OwnProgramWindow {
        source: bench.source
        maker: bench.maker
        needs: bench.needs
        programs: bench.programRows
        controller: bench.controller
        curveColors: ["#58a6ff", "#f3b562", "#56c8a0"]
        openAddress: address => bench.called("page " + address)
    }
}
