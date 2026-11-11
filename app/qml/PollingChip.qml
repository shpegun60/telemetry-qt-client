// While the Watchlist polls: how many Fields and how often, with Stop. It stays
// in the header, so polling can be stopped while the Watchlist is hidden. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TelemetryControls

Rectangle {
    id: chip
    required property QtObject provider
    objectName: "pollingChip"
    implicitWidth: pollRow.implicitWidth + 16
    implicitHeight: 30
    radius: 15
    color: "#1d3a52"
    RowLayout {
        id: pollRow
        anchors.centerIn: parent
        spacing: 8
        Label { text: "Polling " + chip.provider.watchCount + " · " + chip.provider.watchIntervalMs + " ms"; color: "#a8d4f5" }
        LinkButton {
            objectName: "stopPolling"
            text: "Stop"
            tint: "#d6ecff"
            onClicked: chip.provider.stopWatch()
        }
    }
}
