// The Trend dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    // The Watchlist is in sight: the Trend offers to open it only when not.
    property bool watchlistShown: false
    uniqueName: "telemetry.trend"
    title: dock.host.views.titleFor("trend")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(320, 220)
        anchors.fill: parent
        color: Theme.surfaceWindow
        Loader {
            anchors.fill: parent
            sourceComponent: TrendContent {
                watchlistShown: dock.watchlistShown
                onShowWatchlistRequested: dock.host.views.show("watch")
                onShowInFolderRequested: function(localPath) { dock.host.showInFolder(localPath) }
            }
        }
        Label {
            objectName: "filesOnlyTrendHint"
            anchors.centerIn: parent
            width: parent.width - 2 * Type.groupSpacing
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: connection.filesOnly && !recordedTraces.hasDatabase
            // The Watchlist's card explains; the other docks say it once, quietly.
            text: qsTr("No telemetry on this device.")
            font.pointSize: Type.caption
            color: Theme.textMuted
        }
    }
}
