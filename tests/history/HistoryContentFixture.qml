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
