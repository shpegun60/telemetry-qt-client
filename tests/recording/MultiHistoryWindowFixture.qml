// Production HistoryContent with the real SQL-backed controller. MIT.
import QtQuick
import QtQuick.Controls
import Telemetry.UX
import TelemetryClient

ApplicationWindow {
    required property var historyController
    required property var recordingController
    width: 960
    height: 680
    visible: true
    title: qsTr("Recorded multi-series history")
    color: Theme.surfaceWindow
    // The program's own (Main.qml).
    palette.window: Theme.surfaceWindow
    palette.windowText: Theme.textPrimary
    palette.base: Theme.surface
    palette.text: Theme.textPrimary
    palette.button: Theme.buttonFill
    palette.buttonText: Theme.textPrimary
    palette.highlight: Theme.stateSelected
    palette.highlightedText: Theme.selectedForeground
    palette.placeholderText: Theme.textMuted
    palette.mid: Theme.outline
    palette.midlight: Theme.buttonFill
    palette.light: Theme.buttonFillPressed
    palette.dark: Theme.surfaceBar
    palette.shadow: Theme.shadow

    HistoryContent {
        anchors.fill: parent
        history: historyController
        recorder: recordingController
    }
}
