import QtQuick
import QtQuick.Controls
import Telemetry.UX
import TelemetryClient

// The production Trend over a real RecordedTraces, with a recorder whose
// counts are past what a JavaScript number holds.
ApplicationWindow {
    required property var historyController
    width: 960
    height: 570
    visible: true
    title: qsTr("Recorded history fixture")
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
    QtObject {
        id: recordingFixture
        objectName: "recordingFixture"
        property bool busy: false
        property bool starting: false
        property string status: "History saved"
        property string error: ""
        property string databasePath: ""
        property string accepted: "18446744073709551615"
        property string committed: "18446744073709551614"
        property string unrecorded: "0"
    }
    HistoryContent {
        anchors.fill: parent
        history: historyController
        recorder: recordingFixture
    }
}
