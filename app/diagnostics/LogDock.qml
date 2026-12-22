// The Log dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    uniqueName: "telemetry.log"
    title: dock.host.views.titleFor("log")
    LogPanel {
        anchors.fill: parent
        log: eventLog
        shown: eventLogShown
        onSaveRequested: function(capturedText, title) { dock.host.saveLog(capturedText, title) }
    }
}
