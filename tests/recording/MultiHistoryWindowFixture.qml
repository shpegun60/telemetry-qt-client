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

    HistoryContent {
        anchors.fill: parent
        history: historyController
        recorder: recordingController
    }
}
