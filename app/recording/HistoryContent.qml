// The Trend (TR-2): a recorded run drawn by the live Plot's TracePlot, so it
// has everything the Plot has - the cursor and reference with their
// differences, the end pin and Measure, box zoom and Back, copy and CSV, lanes,
// the curve dialog, points, the axis switch and find. The run picker and
// + Value head its header row and the recording's tag ends it; the graph takes
// the rest (the owner, 15 November 2026: "the texts take a lot of space; the
// graph should take that space"). Client-only composition over RecordedTraces
// and WatchRecording: no session, no polling. MIT.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.Recording
import Telemetry.UX

Pane {
    id: content
    objectName: "historyContent"
    required property var history
    required property var recorder
    // A project is open: without one there are no recordings to show.
    property bool projectOpen: true
    // Whether the Watchlist is in sight: Open Watchlist only when it is not.
    property bool watchlistShown: false
    signal showWatchlistRequested()
    // The recording's file in the system's file manager.
    signal showInFolderRequested(string localPath)
    readonly property alias plot: panel.plot
    readonly property bool hasRun: history.hasDatabase && history.runIndex >= 0
    // "22 932": a count kept as its exact digits, grouped for reading.
    function grouped(digits) {
        return String(digits).replace(/\B(?=(\d{3})+(?!\d))/g, Qt.locale().groupSeparator)
    }
    // Reads the recording lost: those never queued, and, once the recording
    // has stopped, those accepted but not saved; -1 when the counts are past
    // what a number holds exactly. While it records, accepted runs ahead of
    // committed by the reads waiting for the next commit (a disk flush, about
    // 13 ms): they are on their way, not lost, and are not counted.
    readonly property real lostReads: {
        const accepted = String(recorder.accepted), committed = String(recorder.committed),
              unqueued = String(recorder.unrecorded)
        const recording = recorder.busy === true
        if (accepted.length > 15 || committed.length > 15 || unqueued.length > 15)
            return (recording || accepted === committed) && unqueued === "0" ? 0 : -1
        return (recording ? 0 : Math.max(0, Number(accepted) - Number(committed))) + Number(unqueued)
    }
    // The recording ended by itself, or is ending: it says why, and up to when
    // its values are saved.
    readonly property bool interrupted: recorder.interrupted === true
    implicitWidth: 480
    implicitHeight: 320
    padding: 0
    palette.window: Theme.surfaceWindow
    palette.base: Theme.surfaceWindow
    palette.windowText: Theme.textPrimary
    palette.text: Theme.textPrimary
    palette.button: Theme.buttonFill
    palette.buttonText: Theme.textPrimary
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentForeground

    TelemetryHistoryPanel {
        id: panel
        anchors.fill: parent
        visible: content.hasRun
        // The dock says the name.
        title: ""
        traces: content.history
        recordingDetail: qsTr("Recording · %1 reads saved").arg(content.grouped(content.recorder.committed))
        onShowInFolderRequested: localPath => content.showInFolderRequested(localPath)
        // Recording now, ended by itself, reads lost, or a lane cut short: one
        // tag; nothing otherwise. The counts are in its tooltip, exact.
        Label {
            id: recordingTag
            objectName: "historyRecordingProgress"
            readonly property bool lost: content.lostReads !== 0
            // Start was pressed and nothing is recorded yet.
            readonly property bool waits: content.recorder.waiting === true
            visible: content.recorder.busy || content.interrupted || lost || content.history.partial
            text: waits ? qsTr("Waiting")
                : content.interrupted ? qsTr("Recording stopped")
                : content.recorder.busy && !lost ? qsTr("Recording")
                // A word for the state only: a count here changed the
                // tag's width with every read and moved the header. The
                // counts are in the tooltip, exact.
                : lost ? qsTr("Reads not saved")
                : qsTr("Partial")
            // Every figure, exact, for the tooltip and a reader.
            readonly property string detail: {
                if (waits)
                    return content.recorder.status
                const saved = qsTr("%1 of %2 reads saved").arg(content.grouped(content.recorder.committed))
                                                          .arg(content.grouped(content.recorder.accepted))
                const parts = content.interrupted ? [content.recorder.status] : []
                parts.push(content.recorder.busy && !content.interrupted ? qsTr("Recording · %1").arg(saved)
                                                                         : qsTr("Last recording: %1").arg(saved))
                // An interrupted one says it in its status.
                if (content.recorder.held && !content.interrupted)
                    parts.push(content.recorder.held)
                if (content.recorder.unrecorded !== "0")
                    parts.push(content.recorder.unrecorded === "1" ? qsTr("1 response could not be queued for saving.")
                               : qsTr("%1 responses could not be queued for saving.").arg(content.grouped(content.recorder.unrecorded)))
                if (lost)
                    parts.push(qsTr("The curves have gaps there. Recording problems are listed in Problems."))
                if (content.history.partial)
                    parts.push(qsTr("A lane changes too often to keep every change of the whole run; zoom in to see them all."))
                return parts.join("\n")
            }
            textFormat: Text.PlainText
            font.pointSize: Type.caption
            color: !waits && (content.interrupted || lost || content.history.partial) ? Theme.warning : Theme.info
            leftPadding: Type.tight
            rightPadding: Type.tight
            background: Rectangle {
                radius: Type.radius
                color: "transparent"
                border.color: recordingTag.color
            }
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            Accessible.description: detail
            HoverHandler { id: tagHover }
            ToolTip.visible: tagHover.hovered
            ToolTip.delay: 500
            ToolTip.text: detail
        }
    }
    Component.onCompleted: panel.plot.objectName = "trendPlot"

    // No run to show: why, and what to do about it.
    ColumnLayout {
        objectName: "trendEmpty"
        visible: !content.hasRun
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Type.groupSpacing, 420)
        spacing: Type.spacing
        Label {
            objectName: "trendEmptyText"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: !content.projectOpen ? qsTr("Open a project to see its recordings.")
                : content.history.problem.length > 0 ? content.history.problem
                : content.history.busy ? qsTr("Reading the recording…")
                : qsTr("Nothing recorded yet. Polling the Watchlist records its values.")
        }
        // Only when the Watchlist is out of sight: it is what records.
        Button {
            objectName: "historyOpenWatchlist"
            Layout.alignment: Qt.AlignHCenter
            visible: content.projectOpen && !content.history.busy && content.history.problem.length === 0 && !content.watchlistShown
            text: qsTr("Open Watchlist")
            onClicked: content.showWatchlistRequested()
        }
    }
}
