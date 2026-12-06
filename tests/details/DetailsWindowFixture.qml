// Actual client style and reusable Details over a real Session provider. MIT.
import QtQuick
import QtQuick.Controls
import Telemetry.UX
import TelemetryClient

ApplicationWindow {
    id: window
    width: 600
    height: 380
    visible: true
    required property var deviceProvider
    property string page: "details"
    property real testBody: 10
    font.pointSize: testBody
    color: Theme.surfaceWindow
    Binding { target: Type; property: "body"; value: window.testBody }
    EndpointPanel {
        objectName: "detailsPanel"
        anchors.fill: parent
        provider: window.deviceProvider
        framed: false
        visible: window.page === "details"
    }
    EndpointTreePanel {
        objectName: "deviceTreePanel"
        anchors.fill: parent
        provider: window.deviceProvider
        framed: false
        previewValues: false
        visible: window.page === "tree"
    }
}
