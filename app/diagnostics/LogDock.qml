// The Log dock (DS-2c): the library's log panel over the window's log; the dock
// says its name. Ctrl+Z is the window's own Undo here, so a cleared log comes
// back from its menu and its notice.
import QtQuick
import QtQuick.Controls
import Telemetry
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias panel: logPanel
    uniqueName: "telemetry.log"
    title: dock.host.views.titleFor("log")
    TelemetryLogPanel {
        id: logPanel
        anchors.fill: parent
        log: eventLog
        title: ""
        takesUndoKey: false
    }
}
