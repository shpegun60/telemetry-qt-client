// While the Watchlist polls: how many Fields and how often, with Stop. It stays
// in the header, so polling can be stopped while the Watchlist is hidden. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls

Rectangle {
    id: chip
    required property QtObject provider
    objectName: "pollingChip"
    implicitWidth: pollRow.implicitWidth + 16
    implicitHeight: Type.controlHeight
    radius: Type.controlHeight / 2
    color: Theme.infoContainer
    RowLayout {
        id: pollRow
        anchors.centerIn: parent
        spacing: Type.padding
        Label {
            text: qsTr("Polling %L1 · %L2 ms").arg(chip.provider.watchCount).arg(chip.provider.watchIntervalMs)
            color: Theme.info
        }
        LinkButton {
            objectName: "stopPolling"
            text: qsTr("Stop")
            tint: Theme.infoLink
            onClicked: chip.provider.stopWatch()
        }
    }
}
