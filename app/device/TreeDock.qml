// The Device tree dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias panel: treePanel
    uniqueName: "telemetry.tree"
    title: dock.host.views.titleFor("tree")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(230, 220)
        anchors.fill: parent
        color: Theme.surfaceWindow
        EndpointTreePanel {
            id: treePanel
            anchors.fill: parent
            reducedMotion: dock.host.reducedMotion
            visible: !connection.filesOnly
            provider: device
            // Its menu and keys plot where the Watchlist's do: on the Plot last in focus.
            drops: device.drops && dock.host.lastPlotTraces ? device.drops.forPlot(dock.host.lastPlotTraces) : device.drops
            framed: false
            openOnLoad: false
            selectionHandler: function(index) { return endpointSelection.request(index) }
            onArrayPictureRequested: path => dock.host.showArray(path)
            emptyText: dock.host.connections.recoveryPending
                ? qsTr("Reconnect to see the device's Fields, Commands and Services.")
                : qsTr("Connect to see the device's Fields, Commands and Services.")
        }
        Label {
            objectName: "filesOnlyTreeHint"
            anchors.centerIn: parent
            width: parent.width - 2 * Type.groupSpacing
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: connection.filesOnly
            // The Watchlist's card explains; the other docks say it once, quietly.
            text: qsTr("No telemetry on this device.")
            font.pointSize: Type.caption
            color: Theme.textMuted
        }
    }
}
