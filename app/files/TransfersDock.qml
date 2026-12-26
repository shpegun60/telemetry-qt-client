// Downloads and writes with their progress and outcome: at the bottom
// beside the Log, opened by a Download or a Write, closed only by hand.
// In its own file (DS-2c); host is the window it belongs to.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    uniqueName: "telemetry.transfers"
    title: dock.host.views.titleFor("transfers")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(300, 120)
        anchors.fill: parent
        color: Theme.surfaceWindow
        DeviceTransfersPanel {
            anchors.fill: parent
            fill: true
            reducedMotion: dock.host.reducedMotion
            transfers: fileTransfers
            // Read-only holds for a file too: no write is begun again from here.
            allowChanges: device.details.allowMutations
            onShowInFolderRequested: function(localPath) { dock.host.showInFolder(localPath) }
        }
    }
}
