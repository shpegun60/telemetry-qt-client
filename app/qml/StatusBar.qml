// The status bar: the connection, the Watchlist's last result, the error count
// (which opens the Log) and the provider's status. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls

Rectangle {
    id: bar
    required property QtObject controller
    required property QtObject session
    required property QtObject provider
    property int errorCount: 0
    signal logRequested()

    // A 24 px target for the error count, 2 px above and below.
    implicitHeight: 28
    color: Theme.surfaceBar

    component StatusLabel: Label {
        color: Theme.textSecondary
        font.pointSize: Type.caption
        textFormat: Text.PlainText
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 16
        StatusLabel {
            objectName: "statusLink"
            text: bar.session.ready ? (bar.controller.activeText.length > 0 ? bar.controller.activeText : qsTr("Connected"))
                : bar.session.connecting ? qsTr("Connecting…") : qsTr("Not connected")
        }
        StatusLabel {
            objectName: "statusWatch"
            text: bar.provider.watchCount > 0
                  ? qsTr("%n watched · %1", "", bar.provider.watchCount).arg(bar.provider.watchStatus) : ""
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        LinkButton {
            objectName: "statusErrors"
            text: qsTr("errors %1").arg(bar.errorCount)
            tint: bar.errorCount > 0 ? Theme.error : Theme.textSecondary
            font.pointSize: Type.caption
            onClicked: bar.logRequested()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Open the Log")
        }
        StatusLabel {
            visible: bar.session.ready
            text: bar.provider.statusText
            elide: Text.ElideRight
            Layout.maximumWidth: 420
        }
    }
}
