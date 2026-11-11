// The connection's state in a word or two, with Retry after a failure; the
// full reason on hover. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TelemetryDark

Rectangle {
    id: chip
    required property QtObject controller
    // While the connection panel is open it names the problem itself.
    property bool panelOpen: false

    objectName: "connectionChip"
    implicitWidth: chipRow.implicitWidth + 20
    implicitHeight: 30
    radius: 15
    color: connection.ready ? "#164b40" : controller.recoveryPending ? "#3a2a10"
         : controller.failure.length > 0 ? "#4d2228" : "#263244"
    RowLayout {
        id: chipRow
        anchors.centerIn: parent
        spacing: 8
        Label {
            objectName: "connectionState"
            text: connection.ready ? "Connected"
                : connection.connecting ? "Connecting…"
                : chip.controller.recoveryPending ? "! Interrupted: reconnect to finish"
                : chip.controller.failure.length > 0 ? "Not connected: " + chip.controller.shortError()
                : chip.controller.selectionProblem.length > 0 && !chip.panelOpen ? chip.controller.selectionProblem
                : "Not connected"
            color: connection.ready ? "#83e1ce" : chip.controller.recoveryPending ? "#e0a84a"
                 : chip.controller.failure.length > 0 ? "#ffb4a8" : "#c3cddd"
            elide: Text.ElideRight
            Layout.maximumWidth: 420
            textFormat: Text.PlainText
        }
        LinkButton {
            objectName: "retryLink"
            visible: !chip.controller.linkBusy && !chip.controller.recoveryPending
                     && chip.controller.failure.length > 0 && chip.controller.lastAttempt.method !== undefined
            text: "Retry"
            onClicked: chip.controller.retry()
            ToolTip.visible: (hovered || visualFocus) && chip.controller.failure.length > 0
            ToolTip.text: chip.controller.failure
        }
    }
    ToolTip.visible: chipArea.containsMouse && (controller.failure.length > 0 || controller.recoveryPending)
    ToolTip.text: controller.recoveryPending ? controller.recoveryExplanation : controller.failure
    MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
}
