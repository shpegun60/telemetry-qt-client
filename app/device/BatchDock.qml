// The Batch dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    uniqueName: "telemetry.batch"
    title: dock.host.views.titleFor("batch")
    Rectangle {
        anchors.fill: parent
        color: Theme.surfaceWindow
        BatchPanel { anchors.fill: parent; provider: device; reducedMotion: dock.host.reducedMotion }
    }
}
