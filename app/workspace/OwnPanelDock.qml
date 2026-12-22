// The "Your own panel" dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    uniqueName: "example.own"
    title: dock.host.views.titleFor("own")
    Rectangle {
        anchors.fill: parent
        color: Theme.surface
        Label {
            anchors.centerIn: parent
            width: parent.width - 32
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: qsTr("Put your own QML here: it gets the same `device` provider and connection.")
            color: Theme.textSecondary
        }
    }
}
