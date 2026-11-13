// Client-only composition over HistoryView and WatchRecording. No Session or polling. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Pane {
    id: content
    objectName: "historyContent"
    required property var history
    required property var recorder
    signal showWatchlistRequested()
    readonly property var selected: history.selectedIndex >= 0 && history.selectedIndex < history.series.length
        ? history.series[history.selectedIndex] : null
    readonly property string selectedName: selected && typeof selected.name === "string" ? selected.name : ""
    property string appliedSource: ""
    property real appliedMinimum: NaN
    property real appliedMaximum: NaN
    implicitWidth: 480
    implicitHeight: 320
    padding: Type.padding
    palette.window: Theme.surfaceWindow
    palette.base: Theme.surfaceWindow
    palette.windowText: Theme.textPrimary
    palette.text: Theme.textPrimary
    palette.button: Theme.buttonFill
    palette.buttonText: Theme.textPrimary
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentForeground

    function applyCommittedViewport() {
        if (!history.hasDatabase || !Number.isFinite(history.viewportMinimum) || !Number.isFinite(history.viewportMaximum)
            || history.viewportMinimum >= history.viewportMaximum)
            return
        // Cursor and counter notifications share changed(). They must not cancel an
        // in-progress local gesture by reapplying an unchanged committed viewport.
        if (appliedSource === history.sourceKey && appliedMinimum === history.viewportMinimum
            && appliedMaximum === history.viewportMaximum)
            return
        appliedSource = history.sourceKey
        appliedMinimum = history.viewportMinimum
        appliedMaximum = history.viewportMaximum
        historyPlot.setViewport(appliedMinimum, appliedMaximum)
    }
    Connections {
        target: content.history
        function onChanged() { Qt.callLater(content.applyCommittedViewport) }
    }
    Component.onCompleted: Qt.callLater(applyCommittedViewport)
    ColumnLayout {
        anchors.fill: parent
        spacing: Type.spacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Type.spacing
            ComboBox {
                id: choice
                objectName: "historySeries"
                Layout.fillWidth: true
                Layout.minimumWidth: Type.controlHeight * 3
                model: content.history.series
                textRole: "label"
                currentIndex: content.history.selectedIndex
                displayText: currentIndex >= 0 ? currentText : qsTr("Choose a recorded Field")
                enabled: count > 0
                Accessible.name: qsTr("Recorded Field")
                onActivated: content.history.select(currentIndex)
            }
            CheckBox {
                objectName: "historyFollow"
                text: qsTr("Follow latest")
                checked: content.history.follow
                enabled: content.history.hasDatabase && content.history.selectedIndex >= 0
                onToggled: content.history.setFollow(checked)
                ToolTip.text: qsTr("Keep the latest recorded values in view. Panning or zooming pauses following.")
                ToolTip.visible: hovered
            }
            Button {
                objectName: "historyRefresh"
                text: qsTr("Refresh")
                enabled: content.history.hasDatabase && !content.history.busy
                onClicked: content.history.refresh()
            }
        }
        Label {
            objectName: "historyDatabasePath"
            Layout.fillWidth: true
            visible: content.history.hasDatabase
            text: content.history.databasePath
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            color: Theme.textMuted
            font.pointSize: Type.caption
            ToolTip.visible: pathHover.hovered && truncated
            ToolTip.text: text
            HoverHandler { id: pathHover }
        }
        Label {
            objectName: "historyRecordingProgress"
            Layout.fillWidth: true
            visible: content.recorder.databasePath.length > 0 || content.recorder.busy
            text: content.recorder.busy
                ? content.recorder.status
                : qsTr("Last recording: saved %1 of %2 accepted").arg(content.recorder.committed).arg(content.recorder.accepted)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            font.pointSize: Type.caption
        }
        Label {
            objectName: "historyUnrecorded"
            Layout.fillWidth: true
            visible: content.recorder.unrecorded !== "0"
            text: qsTr("%1 responses could not be queued for saving.").arg(content.recorder.unrecorded)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.warning
            font.pointSize: Type.caption
        }
        Label {
            objectName: "historyRecordingError"
            Layout.fillWidth: true
            visible: content.recorder.error.length > 0
            text: content.recorder.error
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            color: Theme.error
            ToolTip.visible: recordingErrorHover.hovered && truncated
            ToolTip.text: text
            HoverHandler { id: recordingErrorHover }
        }
        Label {
            objectName: "historyState"
            Layout.fillWidth: true
            visible: content.history.hasDatabase && content.history.status.length > 0
            text: content.history.status
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pointSize: Type.caption
            color: Theme.textSecondary
        }
        Button {
            objectName: "historyOpenWatchlist"
            visible: !content.history.hasDatabase
            text: qsTr("Open Watchlist")
            onClicked: content.showWatchlistRequested()
        }
        HistoryPlot {
            id: historyPlot
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Type.rowHeight * 8
            sourceKey: content.history.sourceKey
            points: content.history.points
            xMinimum: content.history.xMinimum
            xMaximum: content.history.xMaximum
            yMinimum: content.history.yMinimum
            yMaximum: content.history.yMaximum
            seriesName: content.selectedName
            valueUnit: content.history.valueCaption
            loading: content.history.busy
            errorText: content.history.error
            cursorResult: content.history.cursorResult
            emptyText: !content.history.hasDatabase
                ? qsTr("Record a Watchlist or open a history file from Project files.")
                : content.history.series.length === 0 ? qsTr("This history file has no recorded Fields.")
                : content.history.points.length === 0 ? qsTr("No samples in this range.")
                : qsTr("No safely plottable values in this range. Move the cursor for exact stored values and statuses.")
            onViewportRequested: (minimum, maximum) => content.history.viewport(minimum, maximum)
            onCursorRequested: (x, token) => content.history.cursor(x, token)
        }
    }
}
