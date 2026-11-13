// The status bar: the connection and the Watchlist's last result on the
// left; on the right a running transfer's progress (which shows Transfers),
// the Problems counts (which show Problems), the zoom and the provider's
// status. MIT.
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
    // telemetry::ux::ProblemsModel and DeviceFileTransfers.
    required property var problems
    property var transfers: null
    // The program's Zoom: its percentage shows here while it is not 100 %.
    property QtObject zoom: null
    signal problemsRequested()
    signal transfersRequested()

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
            text: bar.session.filesOnly ? qsTr("%1 · files only").arg(bar.controller.activeText.length > 0 ? bar.controller.activeText : qsTr("Connected"))
                : bar.session.ready ? (bar.controller.activeText.length > 0 ? bar.controller.activeText : qsTr("Connected"))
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
        // While a transfer runs: what and how far, with a line along its
        // foot; a click shows Transfers. A failure does not stay here - it
        // becomes a Problem.
        LinkButton {
            id: transferProgress
            objectName: "statusTransfers"
            visible: !!bar.transfers && bar.transfers.activeCount > 0
            Layout.maximumWidth: 220
            text: bar.transfers ? bar.transfers.summary : ""
            tint: Theme.textSecondary
            font.underline: false
            font.pointSize: Type.caption
            // The file's name elided in its middle, so both ends still say.
            contentItem: Label {
                text: transferProgress.text
                font: transferProgress.font
                color: transferProgress.tint
                elide: Text.ElideMiddle
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: bar.transfersRequested()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Show Transfers")
            ProgressLine {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                progress: bar.transfers ? bar.transfers.summaryProgress : -1
                running: transferProgress.visible
                description: transferProgress.text
            }
        }
        StatusProblems {
            problems: bar.problems
            onClicked: bar.problemsRequested()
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
        StatusLabel {
            visible: bar.session.ready
            text: bar.provider.statusText
            elide: Text.ElideRight
            Layout.maximumWidth: 420
        }
    }
}
