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
    signal detailsRequested()
    // What the device is called (TelemetrySession.shownName).
    required property string deviceName
    readonly property string deviceId: chip.session.deviceId
    // The unit's ID, which people paste: on hover and for screen readers.
    readonly property string idText: chip.deviceId.length > 0 ? qsTr("ID %1").arg(chip.deviceId) : ""
    Accessible.role: Accessible.StaticText
    Accessible.name: connectionStateLabel.text
    Accessible.description: chip.controller.linkEstablished ? chip.idText : ""

    objectName: "connectionChip"
    implicitWidth: Math.ceil(chipRow.implicitWidth) + 20
    implicitHeight: Type.controlHeight
    radius: Type.controlHeight / 2
    // A dropped connection is an error, as the status bar's count says.
    readonly property bool dropped: chip.controller.looking || (chip.controller.recoveryPending && !chip.session.ready && !chip.session.connecting)
    color: chip.session.filesOnly ? Theme.warningContainer : chip.session.ready ? Theme.successContainer : chip.dropped ? Theme.errorContainer
         : controller.failure.length > 0 ? Theme.errorContainer : Theme.neutralContainer
    RowLayout {
        id: chipRow
        anchors.centerIn: parent
        width: parent.width - 20
        spacing: Type.padding
        // Files only carries the warning sign; a dropped connection the error's.
        ToolIcon {
            objectName: "connectionWarning"
            visible: chip.session.filesOnly || chip.dropped
            name: chip.dropped ? "error" : "warning"
            color: chip.dropped ? Theme.error : Theme.warning
            Layout.preferredWidth: Type.iconSize
            Layout.preferredHeight: Type.iconSize
            Accessible.ignored: true
        }
        Label {
            id: connectionStateLabel
            objectName: "connectionState"
            // The device's name, once it has said who it is.
            text: chip.controller.closing ? qsTr("Disconnecting…")
                : chip.session.filesOnly ? qsTr("Files only: %1").arg(chip.controller.limitationLabel)
                : chip.session.ready ? (chip.deviceName.length > 0 ? qsTr("Connected · %1").arg(chip.deviceName)
                                                                   : qsTr("Connected"))
                : chip.controller.looking ? qsTr("Looking for %1…").arg(chip.controller.lookingFor)
                : chip.session.connecting ? chip.controller.connectingText
                : chip.controller.recoveryPending ? qsTr("Connection dropped")
                : chip.controller.failure.length > 0
                    ? qsTr("Not connected: %1").arg(Format.shortError(chip.controller.failure))
                : chip.controller.selectionProblem.length > 0 && !chip.panelOpen ? chip.controller.selectionProblem
                : qsTr("Not connected")
            color: chip.session.filesOnly ? Theme.warning : chip.session.ready ? Theme.success : chip.dropped ? Theme.error
                 : chip.controller.failure.length > 0 ? Theme.error : Theme.textSecondary
            elide: Text.ElideRight
            Layout.fillWidth: true
            Layout.maximumWidth: Math.min(Math.ceil(implicitWidth), 420)
            textFormat: Text.PlainText
        }
        LinkButton {
            objectName: "connectionDetails"
            visible: chip.session.filesOnly
            text: qsTr("Details")
            tint: Theme.warning
            onClicked: chip.detailsRequested()
        }
        LinkButton {
            objectName: "retryLink"
            visible: !chip.controller.linkBusy && !chip.controller.recoveryPending && !chip.controller.looking
                     && chip.controller.failure.length > 0 && chip.controller.lastAttempt.method !== undefined
            text: qsTr("Retry")
            onClicked: chip.controller.retry()
            ToolTip.visible: (hovered || visualFocus) && chip.controller.failure.length > 0
            ToolTip.text: chip.controller.failure
        }
    }
    ToolTip.visible: chipArea.containsMouse && (chip.session.filesOnly || controller.failure.length > 0 || controller.recoveryPending
                                                || (chip.session.ready && chip.idText.length > 0))
    ToolTip.text: chip.session.filesOnly ? chip.session.limitationText
                : controller.recoveryPending ? (controller.failure.length > 0
                                                ? qsTr("%1\n%2").arg(controller.failure).arg(controller.recoveryExplanation)
                                                : controller.recoveryExplanation)
                : controller.failure.length > 0 ? controller.failure : chip.idText
    MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
}
