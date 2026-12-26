// The Arrays dock: one array of the device as a picture - the samples of a wave
// as a line, the lines of a spectrum as bars - over the connection this window
// has (telemetrySession). It is read only while it can be seen. What a person
// typed for the step of each array, and the array shown, go into the project.
// In its own file (DS-2c); host is the window it belongs to.
import QtQuick
import QtQuick.Controls
import Telemetry
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias panel: arraysPanel
    // It is asked for again and again, by nobody's hand; and what is on its way
    // for it: also the last reading of a picture that has just gone.
    readonly property bool reading: connection.ready && arraysPanel.path.length > 0 && arraysPanel.array.active
    property bool underWay: false
    readonly property bool quiet: !reading && !connection.busy
    onReadingChanged: if (reading) underWay = true
    onQuietChanged: if (quiet) underWay = false
    // What the project keeps of it.
    function capture() {
        return { path: arraysPanel.path, intervalMs: arraysPanel.interval, looks: arraysPanel.looks }
    }
    // As a project saved it; one from before this tab, or none, saved nothing.
    function restore(saved) {
        const kept = saved && typeof saved === "object" ? saved : ({})
        arraysPanel.path = typeof kept.path === "string" ? kept.path : ""
        arraysPanel.looks = kept.looks && typeof kept.looks === "object" ? kept.looks : ({})
        arraysPanel.interval = typeof kept.intervalMs === "number" && kept.intervalMs >= 100 && kept.intervalMs <= 60000
            ? Math.round(kept.intervalMs) : 500
        arraysPanel.paused = false
    }
    uniqueName: "telemetry.arrays"
    title: dock.host.views.titleFor("arrays")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(320, 220)
        anchors.fill: parent
        color: Theme.surfaceWindow
        TelemetryArrayPanel {
            id: arraysPanel
            objectName: "arraysPanel"
            anchors.fill: parent
            visible: !connection.filesOnly
            session: telemetrySession
        }
        Label {
            objectName: "filesOnlyArraysHint"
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
