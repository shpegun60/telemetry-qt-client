// The connection's state in a word or two, with Retry after a failure; the
// full reason on hover. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import "Format.js" as Format

Rectangle {
    id: chip
    required property QtObject controller
    required property QtObject session
    // While the connection panel is open it names the problem itself.
    property bool panelOpen: false

    objectName: "connectionChip"
    implicitWidth: chipRow.implicitWidth + 20
    implicitHeight: Type.chipHeight
    radius: Type.chipHeight / 2
    color: chip.session.ready ? Theme.successContainer : controller.recoveryPending ? Theme.warningContainer
         : controller.failure.length > 0 ? Theme.errorContainer : Theme.neutralContainer
    RowLayout {
        id: chipRow
        anchors.centerIn: parent
        spacing: 8
        Label {
            objectName: "connectionState"
            text: chip.session.ready ? qsTr("Connected")
                : chip.session.connecting ? qsTr("Connecting…")
                : chip.controller.recoveryPending ? qsTr("! Interrupted: reconnect to finish")
                : chip.controller.failure.length > 0
                    ? qsTr("Not connected: %1").arg(Format.shortError(chip.controller.failure))
                : chip.controller.selectionProblem.length > 0 && !chip.panelOpen ? chip.controller.selectionProblem
                : qsTr("Not connected")
            color: chip.session.ready ? Theme.success : chip.controller.recoveryPending ? Theme.warning
                 : chip.controller.failure.length > 0 ? Theme.error : Theme.textSecondary
            elide: Text.ElideRight
            Layout.maximumWidth: 420
            textFormat: Text.PlainText
        }
        LinkButton {
            objectName: "retryLink"
            visible: !chip.controller.linkBusy && !chip.controller.recoveryPending
                     && chip.controller.failure.length > 0 && chip.controller.lastAttempt.method !== undefined
            text: qsTr("Retry")
            onClicked: chip.controller.retry()
            ToolTip.visible: (hovered || visualFocus) && chip.controller.failure.length > 0
            ToolTip.text: chip.controller.failure
        }
    }
    ToolTip.visible: chipArea.containsMouse && (controller.failure.length > 0 || controller.recoveryPending)
    ToolTip.text: controller.recoveryPending ? controller.recoveryExplanation : controller.failure
    MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
}
