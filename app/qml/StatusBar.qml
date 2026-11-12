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
    // The program's Zoom: its percentage shows here while it is not 100 %.
    property QtObject zoom: null
    signal logRequested()

    // A row high: the error count's target with a little room.
    implicitHeight: Type.rowHeight
    color: Theme.surfaceBar

    component StatusLabel: Label {
        color: Theme.textSecondary
        font.pointSize: Type.caption
        textFormat: Text.PlainText
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Type.groupSpacing
        anchors.rightMargin: Type.groupSpacing
        spacing: Type.groupSpacing
        StatusLabel {
            objectName: "statusLink"
            text: bar.session.ready ? (bar.controller.activeText.length > 0 ? bar.controller.activeText : qsTr("Connected"))
                : bar.session.connecting ? qsTr("Connecting…")
                : bar.controller.recoveryPending ? qsTr("Connection dropped") : qsTr("Not connected")
        }
        StatusLabel {
            objectName: "statusWatch"
            text: bar.provider.watchCount > 0
                  ? qsTr("%n watched · %1", "", bar.provider.watchCount).arg(bar.provider.watchStatus) : ""
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        LinkButton {
            objectName: "statusZoom"
            visible: !!bar.zoom && bar.zoom.percent !== 100
            text: qsTr("%L1 %").arg(bar.zoom ? bar.zoom.percent : 100)
            tint: Theme.textSecondary
            font.pointSize: Type.caption
            onClicked: bar.zoom.reset()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Zoom %L1 % · Ctrl+0 resets").arg(bar.zoom ? bar.zoom.percent : 100)
            Accessible.name: qsTr("Zoom %L1 %, reset to 100 %").arg(bar.zoom ? bar.zoom.percent : 100)
        }
        LinkButton {
            objectName: "statusErrors"
            // A muted "No errors" until there is one; then a link to the Log.
            text: bar.errorCount === 0 ? qsTr("No errors")
                : bar.errorCount === 1 ? qsTr("1 error") : qsTr("%L1 errors").arg(bar.errorCount)
            tint: bar.errorCount > 0 ? Theme.error : Theme.textMuted
            font.underline: bar.errorCount > 0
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
