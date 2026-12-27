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
    readonly property alias plot: plot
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

    TracePlot {
        id: plot
        objectName: "trendPlot"
        anchors.fill: parent
        visible: content.hasRun
        traces: content.history.traces
        recording: true
        writing: content.history.writing
        runName: content.history.run.name !== undefined ? content.history.run.name : ""
        // Why the recording can't be read stands over the graph (message), or here where there is none.
        emptyText: content.history.problem.length > 0 ? content.history.problem
                 : content.history.allRuns ? qsTr("Choose + Value to plot a value across every run.")
                                           : qsTr("Choose + Value to plot a value recorded in this run.")
        emptyHint: ""
        waitingText: content.history.problem.length > 0 ? content.history.problem
                   : content.history.loading ? qsTr("Reading the recording…")
                   : content.history.allRuns ? qsTr("No readings of these values in any run.")
                   : qsTr("No readings of these values in this run.")
        message: content.history.problem.length > 0 ? content.history.problem
               : content.history.emptyView ? (content.history.allRuns ? qsTr("No readings here. Press All to see every run.")
                                                                      : qsTr("No readings here. Press All to see the whole run.")) : ""
        leading: [
            TrendRunPicker {
                history: content.history
                recordingDetail: qsTr("Recording · %1 reads saved").arg(content.grouped(content.recorder.committed))
                onShowInFolderRequested: localPath => content.showInFolderRequested(localPath)
            },
            TrendAddValue {
                history: content.history
            },
            ToolSeparator {}
        ]
        // Recording now, ended by itself, reads lost, or a lane cut short: one
        // tag; nothing otherwise. The counts are in its tooltip, exact.
        trailing: [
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
        ]
    }
    // The axis counts from the run's start unless the project chose the time
    // of day; the choice is the adapter's, so the project keeps it. Every
    // run shown (TR-4): the time of day only, a run's start has no meaning.
    Binding {
        target: plot.view
        property: "fromStart"
        value: content.history.fromStart
    }
    Connections {
        target: plot.view
        function onViewChanged() {
            if (content.history.allRuns) {
                if (plot.view.fromStart)
                    plot.view.fromStart = false
                return
            }
            if (content.history.fromStart !== plot.view.fromStart)
                content.history.fromStart = plot.view.fromStart
        }
    }
    // Another run: the whole of it, and nothing pinned on the one before.
    Connections {
        target: content.history
        function onRunChanged() {
            // The axis first: into or out of every run, the binding hears of
            // it a turn later, and the view's change below would write the
            // old axis back.
            plot.view.fromStart = content.history.fromStart
            plot.view.clearEnd()
            plot.view.clearReference()
            plot.view.hideCursor()
            plot.view.choosePreset(0)
        }
    }
    Component.onCompleted: {
        content.history.view = plot.view
        plot.view.choosePreset(0)
    }
    Component.onDestruction: {
        if (content.history.view === plot.view)
            content.history.view = null
    }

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
