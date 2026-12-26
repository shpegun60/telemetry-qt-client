// More Plots (LP-2): Plot 2 to Plot 5, each with its own curves on the
// Watchlist's readings (WatchTraces.newPlot). They are made at start, so
// the layout keeps their places like any panel's; View > New Plot opens
// the first one closed, emptied, as a tab beside the Plot.
// In its own file (DS-2c).
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: extra
    required property int number
    // The window it belongs to.
    required property var host
    readonly property string name: qsTr("Plot %1").arg(number)
    readonly property var plotTraces: device.plot.traces ? device.plot.traces.newPlot(extra) : null
    uniqueName: "telemetry.plot." + number
    title: name
    // Its steps go where the Plot's go, each step undoing its own Plot.
    Binding {
        target: extra.plotTraces
        property: "history"
        value: device.plot.traces ? device.plot.traces.history : null
        when: !!extra.plotTraces
    }
    onIsFocusedChanged: if (isFocused && plotTraces && !workspaceState.ordering) host.lastPlotTraces = plotTraces
    // Closed while it took Ctrl+P: the Plot takes it again.
    onIsOpenChanged: if (!isOpen && !workspaceState.ordering && host.lastPlotTraces === plotTraces) host.lastPlotTraces = device.plot.traces
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(320, 220)
        anchors.fill: parent
        color: Theme.surfaceWindow
        TracePlot {
            objectName: "livePlot" + extra.number
            anchors.fill: parent
            reducedMotion: extra.host.reducedMotion
            visible: !connection.filesOnly
            // Its own curves; "+ Value" and what a drag from the Device tree puts on it go there.
            provider: device
            traces: extra.plotTraces
            newPlotAvailable: extra.host.freePlot !== null
            onNewPlot: lines => extra.host.newPlot(lines)
        }
        Label {
            objectName: "filesOnlyPlotHint" + extra.number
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
