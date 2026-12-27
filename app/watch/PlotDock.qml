// The live Plot (LP-1): what the Watchlist reads, following the
// newest reading; values are put on it from the Watchlist's menu.
// In its own file (DS-2c); host is the window it belongs to.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias curveColors: livePlot.curveColors
    readonly property var plotTraces: device.plot.traces
    uniqueName: "telemetry.plot"
    title: dock.host.views.titleFor("plot")
    onIsFocusedChanged: if (isFocused && device.plot.traces && !workspaceState.ordering) dock.host.lastPlotTraces = device.plot.traces
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(320, 220)
        anchors.fill: parent
        color: Theme.surfaceWindow
        TracePlot {
            id: livePlot
            objectName: "livePlot"
            anchors.fill: parent
            reducedMotion: dock.host.reducedMotion
            visible: !connection.filesOnly
            // Its curves, "+ Value", and what a drag from the Device tree puts on it.
            provider: device
            newPlotAvailable: dock.host.freePlot !== null
            onNewPlot: lines => dock.host.newPlot(lines)
        }
        Label {
            objectName: "filesOnlyPlotHint"
            anchors.centerIn: parent
            width: parent.width - 2 * Type.groupSpacing
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: connection.filesOnly
            text: qsTr("No telemetry on this device.")
            font.pointSize: Type.caption
            color: Theme.textMuted
        }
    }
}
