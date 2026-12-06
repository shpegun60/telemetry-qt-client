// The Compare dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias tree: compareTreePanel
    uniqueName: "telemetry.compare"
    title: dock.host.views.titleFor("compare")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(560, 300)
        anchors.fill: parent
        color: Theme.surfaceWindow
        // A second device: nothing here is a step of the workspace,
        // and Ctrl+Z does nothing (UR-1).
        UndoScope.inert: true
        SplitView {
            anchors.fill: parent
            orientation: width < 600 ? Qt.Vertical : Qt.Horizontal
            EndpointTreePanel {
                id: compareTreePanel
                objectName: "compareTreePanel"
                reducedMotion: dock.host.reducedMotion
                selectionHandler: function(index) { return compareEndpointSelection.request(index) }
                framed: false
                openOnLoad: false
                // Its Watchlist is not the one on screen: no watching here.
                watchBoxes: false
                SplitView.preferredWidth: 240
                SplitView.preferredHeight: 230
                SplitView.minimumWidth: 220
                SplitView.minimumHeight: 160
                provider: compareDevice
            }
            EndpointPanel {
                SplitView.fillWidth: true
                SplitView.fillHeight: true
                SplitView.minimumWidth: 300
                reducedMotion: dock.host.reducedMotion
                SplitView.minimumHeight: 200
                provider: compareDevice
            }
        }
    }
}
