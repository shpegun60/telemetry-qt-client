// Client-only composition over HistoryView and WatchRecording. No Session or polling. MIT.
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
    signal showWatchlistRequested()
    // The recording's file in the system's file manager.
    signal showInFolderRequested(string localPath)
    // "22 932": a count kept as its exact digits, grouped for reading.
    function grouped(digits) {
        return String(digits).replace(/\B(?=(\d{3})+(?!\d))/g, Qt.locale().groupSeparator)
    }
    // Reads the recording lost: accepted but not saved, plus those never
    // queued; -1 when the counts are past what a number holds exactly.
    readonly property real lostReads: {
        const accepted = String(recorder.accepted), committed = String(recorder.committed),
              unqueued = String(recorder.unrecorded)
        if (accepted.length > 15 || committed.length > 15 || unqueued.length > 15)
            return accepted === committed && unqueued === "0" ? 0 : -1
        return Math.max(0, Number(accepted) - Number(committed)) + Number(unqueued)
    }
    readonly property bool partialHistory: String(history.status).indexOf(qsTr("Partial history")) === 0
    // Whether the Watchlist is in sight: Open Watchlist only when it is not.
    property bool watchlistShown: false
    readonly property var selected: history.selectedIndex >= 0 && history.selectedIndex < history.series.length
        ? history.series[history.selectedIndex] : null
    readonly property string selectedName: selected && typeof selected.name === "string" ? selected.name : ""
    readonly property bool multipleSeries: typeof history.addSeries === "function"
    readonly property var selectedTraces: multipleSeries && typeof history.traces !== "undefined" ? history.traces : []
    readonly property string focusedKey: {
        if (typeof history.focusedKey === "string")
            return history.focusedKey
        for (const trace of selectedTraces) {
            if (trace.index === history.selectedIndex)
                return trace.key
        }
        return ""
    }
    readonly property bool narrowHeader: availableWidth < Type.controlHeight * 22
    property int catalogIndex: -1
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
    function traceFor(key) {
        for (const trace of selectedTraces)
            if (trace.key === key)
                return trace
        return null
    }
    function openTraceSettings(key) {
        const trace = traceFor(key)
        if (!trace || typeof history.configureSeries !== "function")
            return false
        traceSettings.traceKey = key
        traceSettings.traceName = trace.name
        traceSettings.failure = ""
        traceColor.text = trace.color
        traceMultiplier.text = String(typeof trace.multiplier === "number" ? trace.multiplier : 1)
        traceOffset.text = String(typeof trace.offset === "number" ? trace.offset : 0)
        traceSettings.open()
        return true
    }
    Connections {
        target: content.history
        function onChanged() { Qt.callLater(content.applyCommittedViewport) }
    }
    Component.onCompleted: Qt.callLater(applyCommittedViewport)
    ColumnLayout {
        anchors.fill: parent
        spacing: Type.spacing
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: Type.spacing
            columnSpacing: Type.spacing
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.columnSpan: content.narrowHeader ? 2 : 1
                spacing: Type.spacing
                ComboBox {
                    id: choice
                    objectName: "historySeries"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    model: content.history.series
                    textRole: "label"
                    currentIndex: content.multipleSeries && content.catalogIndex >= 0
                        && content.catalogIndex < count ? content.catalogIndex : content.history.selectedIndex
                    displayText: currentIndex >= 0 ? currentText : qsTr("Choose a recorded Field")
                    enabled: count > 0
                    Accessible.name: qsTr("Recorded Field")
                    Accessible.description: content.history.hasDatabase ? qsTr("From %1").arg(content.history.databasePath) : ""
                    ToolTip.visible: hovered && content.history.hasDatabase && !popup.visible
                    ToolTip.delay: 700
                    ToolTip.text: content.history.status.length > 0
                                  ? qsTr("From %1\n%2").arg(content.history.databasePath).arg(content.history.status)
                                  : qsTr("From %1").arg(content.history.databasePath)
                    onActivated: {
                        if (content.multipleSeries)
                            content.catalogIndex = currentIndex
                        else
                            content.history.select(currentIndex)
                    }
                }
                Button {
                    objectName: "historyAddSeries"
                    visible: content.multipleSeries
                    text: qsTr("Add")
                    enabled: content.history.hasDatabase && choice.currentIndex >= 0
                        && content.selectedTraces.length < 16
                    Accessible.name: qsTr("Add selected Field to plot")
                    ToolTip.text: qsTr("Add a curve from this run and session. %1 of 16 selected.")
                        .arg(content.selectedTraces.length)
                    ToolTip.visible: hovered || activeFocus
                    onClicked: content.history.addSeries(choice.currentIndex)
                }
                CheckBox {
                    objectName: "historyFollow"
                    visible: content.history.hasDatabase
                    text: qsTr("Follow")
                    checked: content.history.follow
                    enabled: content.history.hasDatabase && content.history.selectedIndex >= 0
                    onToggled: content.history.setFollow(checked)
                    ToolTip.text: qsTr("Keep the latest recorded values in view. Panning or zooming pauses following.")
                    ToolTip.visible: hovered || activeFocus
                }
                ToolButton {
                    objectName: "historySeriesActions"
                    visible: content.multipleSeries || content.history.hasDatabase
                    text: "⋯"
                    Accessible.name: qsTr("Recorded Field actions")
                    onClicked: seriesActions.popup()
                    Menu {
                        id: seriesActions
                        MenuItem {
                            objectName: "historyShowOnlySeries"
                            visible: content.multipleSeries
                            height: visible ? implicitHeight : 0
                            text: qsTr("Show only this Field")
                            enabled: content.history.hasDatabase && choice.currentIndex >= 0
                            onTriggered: content.history.select(choice.currentIndex)
                        }
                        MenuItem {
                            objectName: "historyRefresh"
                            text: qsTr("Refresh")
                            enabled: content.history.hasDatabase && !content.history.busy
                            onTriggered: content.history.refresh()
                        }
                        MenuSeparator {}
                        MenuItem {
                            objectName: "historyCopyPath"
                            text: qsTr("Copy recording path")
                            enabled: content.history.hasDatabase
                            onTriggered: {
                                pathCopy.text = content.history.databasePath
                                pathCopy.selectAll()
                                pathCopy.copy()
                                pathCopy.text = ""
                            }
                        }
                        MenuItem {
                            objectName: "historyShowInFolder"
                            text: qsTr("Show in folder")
                            enabled: content.history.hasDatabase
                            onTriggered: content.showInFolderRequested(content.history.databasePath)
                        }
                    }
                    TextEdit { id: pathCopy; visible: false }
                }
                // Recording now, or reads lost: one tag; nothing otherwise.
                // The counts are in its tooltip, exact.
                Label {
                    id: recordingTag
                    objectName: "historyRecordingProgress"
                    readonly property bool lost: content.lostReads !== 0
                    visible: content.recorder.busy || lost || content.partialHistory
                    text: content.recorder.busy && !lost ? qsTr("Recording")
                        : lost ? (content.lostReads > 0 ? (content.lostReads === 1 ? qsTr("1 read not saved")
                                                                                 : qsTr("%L1 reads not saved").arg(content.lostReads))
                                                        : qsTr("Reads not saved"))
                        : qsTr("Partial")
                    // Every figure, exact, for the tooltip and a reader.
                    readonly property string detail: {
                        const saved = qsTr("%1 of %2 reads saved").arg(content.grouped(content.recorder.committed))
                                                                  .arg(content.grouped(content.recorder.accepted))
                        const parts = [content.recorder.busy ? qsTr("Recording · %1").arg(saved) : qsTr("Last recording: %1").arg(saved)]
                        if (content.recorder.unrecorded !== "0")
                            parts.push(content.recorder.unrecorded === "1" ? qsTr("1 response could not be queued for saving.")
                                       : qsTr("%1 responses could not be queued for saving.").arg(content.grouped(content.recorder.unrecorded)))
                        if (lost)
                            parts.push(qsTr("The curves have gaps there. Recording problems are listed in Problems."))
                        if (content.partialHistory)
                            parts.push(content.history.status)
                        return parts.join("\n")
                    }
                    textFormat: Text.PlainText
                    font.pointSize: Type.caption
                    color: lost || content.partialHistory ? Theme.warning : Theme.info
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
        }
        // The recording's file, its counts, its errors (in Problems) and the
        // reader's status no longer take the dock's height: the series' and
        // the tag's tooltips and the ⋯ menu carry them (the owner, 15 Nov
        // 2026: "the graph should take that space").
        // Only when the Watchlist is out of sight: it is what records.
        Button {
            objectName: "historyOpenWatchlist"
            visible: !content.history.hasDatabase && !content.watchlistShown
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
            traces: content.selectedTraces
            focusedKey: content.focusedKey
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
                : content.multipleSeries && content.selectedTraces.length === 0
                    ? qsTr("Choose a recorded Field and press Add to plot it.")
                : content.history.points.length === 0 ? qsTr("No samples in this range.")
                : qsTr("No safely plottable values in this range. Move the cursor for exact stored values and statuses.")
            onViewportRequested: (minimum, maximum) => content.history.viewport(minimum, maximum)
            onCursorRequested: (x, token) => content.history.cursor(x, token)
            onTraceVisibilityRequested: (key, visible) => content.history.setSeriesVisible(key, visible)
            onTraceFocusRequested: key => content.history.focusSeries(key)
            onTraceRemovalRequested: key => content.history.removeSeries(key)
            onTraceSettingsRequested: key => content.openTraceSettings(key)
        }
    }
    Dialog {
        id: traceSettings
        objectName: "historyTraceSettings"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(460, (parent ? parent.width : 460) - 2 * Type.groupSpacing)
        height: Math.min(implicitHeight, Math.max(0,
            (parent ? parent.height : implicitHeight) - 2 * Type.groupSpacing))
        modal: true
        // One heading: the curve's own name.
        title: qsTr("%1 curve").arg(traceName)
        closePolicy: Popup.CloseOnEscape
        property string traceKey: ""
        property string traceName: ""
        property string failure: ""
        readonly property bool validColor: /^#[0-9a-fA-F]{6}$/.test(traceColor.text.trim())
        readonly property var multiplier: finiteDecimal(traceMultiplier.text)
        readonly property var offset: finiteDecimal(traceOffset.text)
        readonly property bool valid: validColor && multiplier !== null && offset !== null
        readonly property var colors: ["#58a6ff", "#f3b562", "#56c8a0", "#d49bff",
            "#ff7e8f", "#62d4e6", "#d8ce67", "#a3b8cc",
            "#9cc3ff", "#e98b55", "#a5d98c", "#ed9fce",
            "#b6a0ef", "#7ac7c4", "#cfaa85", "#c7cdd5"]
        function finiteDecimal(text) {
            const clean = text.trim()
            if (!/^[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?$/.test(clean))
                return null
            const value = Number(clean)
            return Number.isFinite(value) ? value : null
        }
        function apply() {
            if (!valid)
                return
            if (!content.history.configureSeries(traceKey, traceColor.text.trim(), multiplier, offset)) {
                failure = qsTr("The curve settings could not be applied. Select the curve again and retry.")
                return
            }
            close()
        }
        onOpened: {
            traceMultiplier.forceActiveFocus(Qt.TabFocusReason)
            traceMultiplier.selectAll()
        }
        Connections {
            target: content
            function onSelectedTracesChanged() {
                if (traceSettings.visible && !content.traceFor(traceSettings.traceKey))
                    traceSettings.close()
            }
        }
        contentItem: ScrollView {
            id: settingsScroll
            implicitHeight: settingsFields.implicitHeight
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                id: settingsFields
                width: settingsScroll.availableWidth
                spacing: Type.spacing
                Label { text: qsTr("Color"); color: Theme.textSecondary }
                GridLayout {
                    Layout.fillWidth: true
                    columns: settingsScroll.availableWidth < Type.controlHeight * 8 + Type.tight * 7 ? 4 : 8
                    columnSpacing: Type.tight
                    rowSpacing: Type.tight
                    Repeater {
                        model: traceSettings.colors
                        delegate: ToolButton {
                            id: swatch
                            required property string modelData
                            required property int index
                            objectName: "historyTraceColorPreset_" + index
                            Layout.fillWidth: true
                            implicitWidth: Type.controlHeight
                            implicitHeight: Type.controlHeight
                            Accessible.name: qsTr("Use color %1").arg(modelData)
                            onClicked: traceColor.text = swatch.modelData
                            background: Rectangle {
                                radius: Type.radius
                                color: swatch.down ? Theme.statePressed
                                     : swatch.hovered ? Theme.stateHover : "transparent"
                                border.width: swatch.visualFocus ? 2 : 0
                                border.color: Theme.focusRing
                            }
                            contentItem: Rectangle {
                                implicitWidth: Type.iconSize
                                implicitHeight: Type.iconSize
                                color: swatch.modelData
                                radius: Type.radius
                                border.width: traceColor.text.toLowerCase() === swatch.modelData ? 2 : 0
                                border.color: Theme.textPrimary
                            }
                        }
                    }
                }
                TextField {
                    id: traceColor
                    objectName: "historyTraceColor"
                    Layout.fillWidth: true
                    maximumLength: 7
                    selectByMouse: true
                    Accessible.name: qsTr("Curve color in hexadecimal")
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Display only: y = k × recorded value + b")
                    color: Theme.textSecondary
                    wrapMode: Text.Wrap
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: settingsScroll.availableWidth < Type.controlHeight * 12 ? 1 : 2
                    columnSpacing: Type.spacing
                    rowSpacing: Type.spacing
                    Label { text: qsTr("Multiplier k"); color: Theme.textSecondary }
                    TextField {
                        id: traceMultiplier
                        objectName: "historyTraceMultiplier"
                        Layout.fillWidth: true
                        selectByMouse: true
                        Accessible.name: qsTr("Display multiplier k")
                        onAccepted: traceSettings.apply()
                    }
                    Label { text: qsTr("Offset b"); color: Theme.textSecondary }
                    TextField {
                        id: traceOffset
                        objectName: "historyTraceOffset"
                        Layout.fillWidth: true
                        selectByMouse: true
                        Accessible.name: qsTr("Display offset b")
                        onAccepted: traceSettings.apply()
                    }
                }
                Button {
                    objectName: "historyTraceResetTransform"
                    text: qsTr("Reset transform")
                    flat: true
                    // Its words on the labels' edge, not indented by its padding.
                    Layout.leftMargin: -leftPadding
                    onClicked: { traceMultiplier.text = "1"; traceOffset.text = "0" }
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Stored samples and exact raw values stay unchanged. All visible curves share one value axis.")
                    color: Theme.textMuted
                    font.pointSize: Type.caption
                    wrapMode: Text.Wrap
                }
                Label {
                    objectName: "historyTraceSettingsProblem"
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: !traceSettings.validColor ? qsTr("Use a six-digit color, for example #58a6ff.")
                        : traceSettings.multiplier === null || traceSettings.offset === null
                            ? qsTr("Enter finite numbers for k and b.") : traceSettings.failure
                    textFormat: Text.PlainText
                    color: Theme.error
                    wrapMode: Text.Wrap
                }
            }
        }
        footer: DialogButtonBox {
            Button {
                id: settingsApply
                objectName: "historyTraceSettingsApply"
                text: qsTr("Apply")
                enabled: traceSettings.valid
                // The box clears highlighted on its buttons; primary stays.
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: traceSettings.apply()
            }
            Button {
                objectName: "historyTraceSettingsCancel"
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
    }
}
