import QtQuick
import QtQuick.Controls
import Telemetry.UX
ApplicationWindow {
    width: 960
    height: 570
    visible: true
    title: qsTr("Recorded history fixture")
    color: Theme.surfaceWindow
    QtObject {
        id: historyFixture
        objectName: "historyFixture"
        signal changed()
        property var series: [ {label: "Run 12 / device Supply / voltage", name: "Supply voltage"}, {label: "Run 12 / device Supply / current", name: "Supply current"} ]
        property int selectedIndex: 0
        property var points: []
        property real xMinimum: 0
        property real xMaximum: 10
        property real yMinimum: -1.5
        property real yMaximum: 1.5
        property real viewportMinimum: 0
        property real viewportMaximum: 10
        property string valueCaption: "V"
        property string sourceKey: "run12.voltage"
        property var cursorResult: null
        property bool busy: false
        property string error: ""
        property string status: "201 samples · host arrival time"
        property bool follow: true
        property string databasePath: "C:/Projects/Power-analyzer/history/recording.sqlite"
        property bool hasDatabase: true
        property int selectionCalls: 0
        property int viewportCalls: 0
        property int cursorCalls: 0
        property int refreshCalls: 0
        property int followCalls: 0
        function select(index) { ++selectionCalls; selectedIndex = index; sourceKey = "run12." + index; changed(); return true }
        function viewport(minimum, maximum) { ++viewportCalls; viewportMinimum = minimum; viewportMaximum = maximum; follow = false; changed(); return true }
        function cursor(x, token) { ++cursorCalls; cursorResult = {token: token, requestX: x, sampleX: x, text: "18446744073709551615", state: "value"}; changed() }
        function setFollow(value) { ++followCalls; follow = value; changed() }
        function refresh() { ++refreshCalls; changed() }
    }
    QtObject {
        id: recordingFixture
        objectName: "recordingFixture"
        property bool busy: false
        property bool starting: false
        property string status: "History saved"
        property string error: ""
        property string databasePath: "C:/Projects/Power-analyzer/history/recording.sqlite"
        property string accepted: "18446744073709551615"
        property string committed: "18446744073709551614"
        property string unrecorded: "0"
    }
    HistoryContent {
        anchors.fill: parent
        history: historyFixture
        recorder: recordingFixture
    }
}
