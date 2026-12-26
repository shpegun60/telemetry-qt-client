// The Watchlist dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    // Problems' Go to (VL-3 V1): the watched value at path made current.
    function revealPath(path) {
        return watchPanel.revealPath(path)
    }
    // Values put on the list from a decoded file's row: the panel selects
    // them and says so on its own line, when it is on the screen.
    readonly property bool listShown: watchPanel.visible
    function add(items) {
        return watchPanel.dropPaths({ from: "device", items: items })
    }
    uniqueName: "telemetry.watch"
    title: dock.host.views.titleFor("watch")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(400, 240)
        anchors.fill: parent
        color: Theme.surfaceWindow
        WatchlistPanel {
            id: watchPanel
            visible: !connection.filesOnly
            // Out of the keys' reach under the start card, which hides it.
            enabled: !startCard.visible
            anchors.fill: parent
            provider: device
            plotTraces: dock.host.lastPlotTraces
            reducedMotion: dock.host.reducedMotion
            operationActive: watchRecording.busy
            startHandler: function(polling) { dock.host.startRecordedWatch(polling) }
            stopHandler: function() { dock.host.stopRecordedWatch() }
            onArrayPictureRequested: path => dock.host.showArray(path)
            expanded: true
            collapsible: false
            framed: false
            // The status bar already says how polling went.
            statusShown: false
        }
        StartCard {
            id: startCard
            anchors.fill: parent
            controller: dock.host.connections
            session: connection
            project: dock.host.activeProject
            projects: dock.host.recentList
            projectConnection: dock.host.projectConnection
            newProjectAction: dock.host.actions.newProjectAction
            openProjectAction: dock.host.actions.openProjectAction
            visible: !connection.ready && !connection.filesOnly && device.watch.count === 0
            onProjectRequested: function(path) { dock.host.openRecent(path) }
        }
        ColumnLayout {
            objectName: "filesOnlyCard"
            anchors.centerIn: parent
            width: Math.min(parent.width - 2 * Type.groupSpacing, 480)
            visible: connection.filesOnly
            spacing: Type.padding
            Label {
                text: qsTr("Telemetry is unavailable")
                font.pointSize: Type.heading
                font.weight: Type.headingWeight
                color: Theme.textPrimary
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
            Label {
                objectName: "filesOnlyReason"
                text: connection.limitationText
                color: Theme.textSecondary
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
            // The way on, as the card's one button; details as a link.
            Button {
                objectName: "filesOnlyOpenFiles"
                highlighted: true
                text: qsTr("Open device files")
                onClicked: dock.host.showPanelByName("files")
            }
            LinkButton {
                objectName: "filesOnlyDetails"
                tint: Theme.textSecondary
                text: qsTr("Show details in Problems")
                onClicked: dock.host.actions.problemsAction.trigger()
            }
        }
    }
}
