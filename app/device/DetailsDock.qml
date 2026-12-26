// The Details dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    uniqueName: "telemetry.endpoint"
    title: dock.host.views.titleFor("details")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(300, 200)
        anchors.fill: parent
        color: Theme.surfaceWindow
        // What Details sends is not undone: Ctrl+Z here says so (UR-1).
        EndpointPanel {
            id: detailsPanel
            objectName: "detailsPanel"
            anchors.fill: parent
            reducedMotion: dock.host.reducedMotion
            visible: !connection.filesOnly
            provider: device
            UndoScope.refusal: detailsPanel.undoRefusal
            onArrayPictureRequested: path => dock.host.showArray(path)
        }
        Label {
            objectName: "filesOnlyDetailsHint"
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
