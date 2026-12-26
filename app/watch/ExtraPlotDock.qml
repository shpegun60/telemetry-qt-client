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
    // Made once: the provider says "changed" at every read and connection, and newPlot() in the
    // binding alone put new, empty curves in the place of these each time.
    readonly property var made: ({})
    readonly property var plotTraces: {
        if (!made.traces && device.plot.traces)
            made.traces = device.plot.traces.newPlot(extra)
        return made.traces || null
    }
    uniqueName: "telemetry.plot." + number
    title: name
    // Its steps go where the Plot's go, each step undoing its own Plot.
    Binding {
        target: extra.plotTraces
        property: "history"
        value: device.plot.traces ? device.plot.traces.history : null
        when: !!extra.plotTraces
    }
    onIsFocusedChanged: if (isFocused && plotTraces) host.lastPlotTraces = plotTraces
    // Closed while it took Ctrl+P: the Plot takes it again.
    onIsOpenChanged: if (!isOpen && host.lastPlotTraces === plotTraces) host.lastPlotTraces = device.plot.traces
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(320, 220)
        anchors.fill: parent
        color: Theme.surfaceWindow
        TracePlot {
            objectName: "livePlot" + extra.number
            anchors.fill: parent
            reducedMotion: extra.host.reducedMotion
            visible: !connection.filesOnly
            // Its curves alone: the provider's own drop draws on the first Plot, and with
            // the Watchlist alone a group too large for this Plot would join the Watchlist
            // and not be drawn. So a drag from the Device tree is refused here, in words.
            traces: extra.plotTraces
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
