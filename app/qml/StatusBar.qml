// The status bar: the connection, the Watchlist's last result, the error count
// (which opens the Log) and the provider's status. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TelemetryDark

Rectangle {
    id: bar
    required property QtObject controller
    property int errorCount: 0
    signal logRequested()

    implicitHeight: 26
    color: "#151d28"
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 16
        Label {
            objectName: "statusLink"
            text: connection.ready ? (bar.controller.activeText.length > 0 ? bar.controller.activeText : "Connected")
                : connection.connecting ? "Connecting…" : "Not connected"
            color: "#9fb0c3"
            font.pixelSize: 12
        }
        Label {
            objectName: "statusWatch"
            text: device.watchCount > 0 ? device.watchCount + " watched · " + device.watchStatus : ""
            color: "#9fb0c3"
            font.pixelSize: 12
            textFormat: Text.PlainText
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        LinkButton {
            objectName: "statusErrors"
            text: "errors " + bar.errorCount
            tint: bar.errorCount > 0 ? "#ffb4a8" : "#9fb0c3"
            font.pixelSize: 12
            onClicked: bar.logRequested()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: "Open the Log"
        }
        Label {
            visible: connection.ready
            text: device.statusText
            color: "#9fb0c3"
            font.pixelSize: 12
            textFormat: Text.PlainText
            elide: Text.ElideRight
            Layout.maximumWidth: 420
        }
    }
}
