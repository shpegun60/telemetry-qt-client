// While the Watchlist polls: how many Fields and how often, with Stop. It stays
// in the header, so polling can be stopped while the Watchlist is hidden. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls

Rectangle {
    id: chip
    required property QtObject provider
    property var stopHandler: null
    objectName: "pollingChip"
    implicitWidth: pollRow.implicitWidth + 16
    implicitHeight: Type.controlHeight
    radius: Type.controlHeight / 2
    color: Theme.infoContainer
    RowLayout {
        id: pollRow
        anchors.centerIn: parent
        spacing: Type.padding
        Label {
            objectName: "pollingText"
            // Behind, the period polling reads at (WL-6), not the interval asked for.
            readonly property var pace: chip.provider.watch.pace !== undefined && chip.provider.watch.pace !== null
                                        ? chip.provider.watch.pace : ({})
            readonly property int ms: chip.provider.watch.interval > 0 && pace.behind === true && pace.polling === true
                                      ? Math.round(pace.achievedPeriodMs) : chip.provider.watch.interval
            // Values the device pushes (SUB-1) are watched, not polled.
            readonly property int pushed: typeof pace.pushed === "number" && pace.polling === true ? pace.pushed : 0
            readonly property string every: ms === 60000 ? qsTr("1 min") : ms >= 1000 ? qsTr("%L1 s").arg(ms / 1000) : qsTr("%1 ms").arg(ms)
            text: pushed > 0 ? (ms === 0 ? qsTr("Watching %L1 · %L2 pushed · continuously").arg(chip.provider.watch.count).arg(pushed)
                                         : qsTr("Watching %L1 · %L2 pushed · every %3").arg(chip.provider.watch.count).arg(pushed).arg(every))
                : ms === 0 ? qsTr("Polling %L1 · continuously").arg(chip.provider.watch.count)
                : qsTr("Polling %L1 · every %2").arg(chip.provider.watch.count).arg(every)
            color: Theme.info
        }
        LinkButton {
            objectName: "stopPolling"
            text: qsTr("Stop")
            tint: Theme.infoLink
            onClicked: typeof chip.stopHandler === "function" ? chip.stopHandler() : chip.provider.watch.stop()
        }
    }
}
