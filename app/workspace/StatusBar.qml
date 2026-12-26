// The status bar: on the left the connection a device is reached through
// (the header's chip already says whether it is connected and the device's
// own name), the Watchlist, and the latest passing status; on the right, in
// places that never move, a running transfer's progress (which shows
// Transfers), the Problems counts (which show Problems) and the zoom. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry
import TelemetryControls

Rectangle {
    id: bar
    required property QtObject controller
    required property QtObject session
    required property QtObject provider
    // The window's log, whose problems are counted, and DeviceFileTransfers.
    required property TelemetryLog log
    property var transfers: null
    // The program's Zoom: its percentage shows here while it is not 100 %.
    property QtObject zoom: null
    signal problemsRequested()
    signal transfersRequested()
    // Words that pass by in the status line for a while: what an Undo or a
    // Redo did when no panel's notice says it, or a project switch.
    property string said: ""
    function say(text) {
        said = text
        saidFor.restart()
    }
    // Words that stay in the status line while they are true.
    property string lasting: ""
    Timer {
        id: saidFor
        interval: 8000
        onTriggered: bar.said = ""
    }

    // A row high: the error count's target with a little room.
    implicitHeight: Type.rowHeight
    color: Theme.surfaceBar

    function intervalText(ms) {
        return ms % 1000 === 0 ? qsTr("%L1 s").arg(ms / 1000) : qsTr("%L1 ms").arg(ms)
    }
    component StatusLabel: Label {
        color: Theme.textSecondary
        font.pointSize: Type.caption
        textFormat: Text.PlainText
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Type.groupSpacing
        anchors.rightMargin: Type.groupSpacing
        // Groups apart: "via …", the Watchlist, a passing status.
        spacing: Type.groupSpacing * 2
        // Not connected, connecting or dropped: the chip says so, once.
        StatusLabel {
            objectName: "statusLink"
            visible: text.length > 0
            text: bar.session.filesOnly ? qsTr("%1 · files only").arg(bar.controller.activeText.length > 0 ? bar.controller.activeText : qsTr("Connected"))
                : bar.session.ready && bar.controller.activeText.length > 0 ? qsTr("via %1").arg(bar.controller.activeText)
                : ""
            elide: Text.ElideRight
            Layout.maximumWidth: 280
        }
        StatusLabel {
            objectName: "statusWatch"
            visible: text.length > 0
            // Polling, its latest result; stopped, simply that. Behind, the
            // period it reads at (WL-6), not the interval asked for.
            readonly property var pace: bar.provider.watch.pace !== undefined && bar.provider.watch.pace !== null
                                        ? bar.provider.watch.pace : ({})
            readonly property int everyMs: pace.behind === true && pace.polling === true
                                           ? Math.round(pace.achievedPeriodMs) : bar.provider.watch.interval
            // Values the device pushes (SUB-1) instead of being polled.
            readonly property int pushed: typeof pace.pushed === "number" && pace.polling === true ? pace.pushed : 0
            text: bar.provider.watch.count === 0 ? ""
                : bar.provider.watch.active && pushed > 0
                    ? (bar.provider.watch.interval > 0
                       ? qsTr("%n watched · %1 pushed · every %2", "", bar.provider.watch.count).arg(pushed).arg(bar.intervalText(everyMs))
                       : qsTr("%n watched · %1 pushed · continuously", "", bar.provider.watch.count).arg(pushed))
                : bar.provider.watch.active
                    ? (bar.provider.watch.interval > 0
                       ? qsTr("%n watched · polling every %1", "", bar.provider.watch.count).arg(bar.intervalText(everyMs))
                       : qsTr("%n watched · polling continuously", "", bar.provider.watch.count))
                : qsTr("%n watched · not polling", "", bar.provider.watch.count)
            elide: Text.ElideRight
            Layout.maximumWidth: 360
        }
        // What just happened ("Read complete"): it comes and goes here, on
        // the left, where nothing after it moves.
        StatusLabel {
            id: passing
            objectName: "statusPassing"
            readonly property bool shown: bar.session.ready || bar.said.length > 0 || bar.lasting.length > 0
            visible: shown
            text: bar.said.length > 0 ? bar.said : bar.lasting.length > 0 ? bar.lasting : bar.provider.statusText
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Item { Layout.fillWidth: true; visible: !passing.shown }
        // While a transfer runs: what and how far, with a line along its
        // foot; a click shows Transfers. A failure does not stay here - it
        // becomes a Problem.
        LinkButton {
            id: transferProgress
            objectName: "statusTransfers"
            visible: !!bar.transfers && bar.transfers.activeCount > 0
            Layout.maximumWidth: 220
            text: bar.transfers ? bar.transfers.summary : ""
            tint: Theme.textSecondary
            font.underline: false
            font.pointSize: Type.caption
            // The file's name elided in its middle, so both ends still say.
            contentItem: Label {
                text: transferProgress.text
                font: transferProgress.font
                color: transferProgress.tint
                elide: Text.ElideMiddle
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: bar.transfersRequested()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Show Transfers")
            ProgressLine {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                progress: bar.transfers ? bar.transfers.summaryProgress : -1
                running: transferProgress.visible
                description: transferProgress.text
            }
        }
        // The count of Problems, always there so the target never moves; a click
        // shows Problems wherever it is docked.
        TelemetryProblemsButton {
            log: bar.log
            quiet: true
            opensList: false
            onClicked: bar.problemsRequested()
        }
        LinkButton {
            objectName: "statusZoom"
            visible: !!bar.zoom && bar.zoom.percent !== 100
            text: qsTr("%L1 %").arg(bar.zoom ? bar.zoom.percent : 100)
            tint: Theme.textSecondary
            font.pointSize: Type.caption
            onClicked: bar.zoom.reset()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Zoom %L1 % · Ctrl+0 resets").arg(bar.zoom ? bar.zoom.percent : 100)
            Accessible.name: qsTr("Zoom %L1 %, reset to 100 %").arg(bar.zoom ? bar.zoom.percent : 100)
        }
    }
}
