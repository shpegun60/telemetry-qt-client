// Host-only Qt Graphs history renderer. No Session, polling or raw-value conversion. MIT.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models
import QtGraphs
import Telemetry.UX

Pane {
    id: plot
    objectName: "historyPlot"
    required property string sourceKey
    property var points: []
    property bool step: false
    // Empty preserves the single-series interface. The host owns identities,
    // colours, the common value scale and all exact cursor text.
    property var traces: []
    property string focusedKey: ""
    property real xMinimum: 0
    property real xMaximum: 1
    property real yMinimum: -1
    property real yMaximum: 1
    property string seriesName: ""
    property string valueUnit: ""
    property string emptyText: qsTr("No samples in this range")
    property bool loading: false
    property string errorText: ""
    // A reply to cursorRequested: {token, requestX, sampleX, text, state: value|gap|empty}.
    // text is supplied by the host from raw storage, never derived from plot doubles.
    property var cursorResult: null
    signal viewportRequested(real minimum, real maximum)
    signal cursorRequested(real x, string token)
    signal traceVisibilityRequested(string key, bool visible)
    signal traceFocusRequested(string key)
    signal traceRemovalRequested(string key)
    signal traceSettingsRequested(string key)
    readonly property var renderer: graphView
    readonly property bool rendererReady: graphView.width > 0 && graphView.height > 0
    readonly property real viewportMinimum: internals.minimum
    readonly property real viewportMaximum: internals.maximum
    readonly property int plottedPointCount: renderer ? renderer.displayPointCount : 0
    readonly property var preparedTraces: validateTraces(traces)
    readonly property bool traceMode: preparedTraces.traces.length > 0 || preparedTraces.error.length > 0
    readonly property int validPointCount: traceMode ? preparedTraces.finiteCount : validated.finiteCount
    readonly property int gapCount: traceMode ? preparedTraces.gapCount : validated.gapCount
    readonly property bool displayTransformed: preparedTraces.traces.some(trace => trace.visible && trace.transformed)
    readonly property string axisValueCaption: !displayTransformed ? valueUnit
        : valueUnit.length === 0 || valueUnit === qsTr("Value") ? qsTr("Display value")
        : qsTr("Display value · %1").arg(valueUnit)
    readonly property bool cursorVisible: visible && pointer.containsMouse && !pointer.pressed
    readonly property real requestedCursorX: internals.requestedCursorX
    readonly property string requestedCursorToken: internals.requestedCursorToken
    readonly property string inputError: !validBounds ? qsTr("The plot range is invalid.")
        : traceMode ? preparedTraces.error : validated.error
    readonly property bool validBounds: Number.isFinite(xMinimum) && Number.isFinite(xMaximum)
        && xMinimum < xMaximum && Number.isFinite(xMaximum - xMinimum)
        && Number.isFinite(yMinimum) && Number.isFinite(yMaximum) && yMinimum < yMaximum
        && Number.isFinite(yMaximum - yMinimum)
    readonly property var validated: validatePoints(points, step)
    readonly property bool canInspect: inputError.length === 0 && errorText.length === 0
        && (traceMode ? preparedTraces.pointCount > 0 : validated.points.length > 0)
    readonly property bool hasData: inputError.length === 0 && errorText.length === 0 && validPointCount > 0
    readonly property bool currentCursor: cursorResult !== null
        && typeof cursorResult === "object" && Number.isFinite(cursorResult.requestX)
        && cursorResult.requestX === internals.requestedCursorX
        && internals.requestedCursorToken.length > 0 && cursorResult.token === internals.requestedCursorToken
    readonly property string cursorCaption: !currentCursor ? qsTr("Looking up sample…")
        : (cursorResult.state === "value" || cursorResult.state === "gap")
            && typeof cursorResult.text === "string" && cursorResult.text.length > 0 ? cursorResult.text
        : cursorResult.state === "gap" ? qsTr("No value at this time (gap)") : qsTr("No sample at this time")
    readonly property var cursorSamples: traceCursorRows()
    // When the cursor stands: the run's seconds, then the PC's time of day,
    // from a recorded sample's arrival and its distance to the cursor.
    readonly property string cursorTimeText: {
        if (!traceMode || !currentCursor || !cursorResult.samples || !Number.isFinite(cursorResult.requestX))
            return ""
        const x = cursorResult.requestX
        let clock = ""
        for (let i = 0; i < cursorResult.samples.length; ++i) {
            const sample = cursorResult.samples[i]
            if (sample && Number(sample.utcMs) > 0 && Number.isFinite(sample.sampleX)) {
                clock = Qt.formatTime(new Date(Number(sample.utcMs) + (x - sample.sampleX) * 1000), "HH:mm:ss.zzz") // untranslated: a time format pattern, not words
                break
            }
        }
        const seconds = Number(x).toLocaleString(Qt.locale(), "f", 3)
        return clock.length > 0 ? qsTr("t = %1 s · %2").arg(seconds).arg(clock) : qsTr("t = %1 s").arg(seconds)
    }
    readonly property real crosshairX: !traceMode && currentCursor && Number.isFinite(cursorResult.sampleX)
        ? cursorResult.sampleX : internals.hoverX
    implicitWidth: 480
    implicitHeight: 300
    padding: Type.padding
    palette.window: Theme.surfaceWindow
    palette.base: Theme.surfaceWindow
    palette.windowText: Theme.textPrimary
    palette.text: Theme.textPrimary
    palette.button: Theme.buttonFill
    palette.buttonText: Theme.textPrimary
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentForeground
    activeFocusOnTab: true
    Accessible.role: Accessible.Graphic
    Accessible.name: seriesName.length ? qsTr("Recorded history for %1").arg(seriesName) : qsTr("Recorded history")
    Accessible.description: qsTr("Drag to pan. Use the wheel or plus and minus keys to zoom. Home fits the full range.")

    QtObject {
        id: internals
        property real minimum: 0
        property real maximum: 1
        property bool initialized: false
        property real hoverX: NaN
        property real requestedCursorX: NaN
        property int nextCursorToken: 0
        property string requestedCursorToken: ""
        property real pressX: 0
        property real pressMinimum: 0
        property real pressMaximum: 1
    }
    function tickStep(span, targetCount) {
        const raw = span / Math.max(2, targetCount)
        const magnitude = Math.pow(10, Math.floor(Math.log10(raw)))
        const normalized = raw / magnitude
        return (normalized <= 1 ? 1 : normalized <= 2 ? 2 : normalized <= 5 ? 5 : 10) * magnitude
    }
    function axisLabelFormat(minimum, maximum, step) {
        const magnitude = Math.max(Math.abs(minimum), Math.abs(maximum))
        if (!(magnitude > 0) || (magnitude >= 1e-4 && magnitude < 1e6))
            return ""
        const digits = Math.max(4, Math.min(17, 2 + Math.ceil(Math.log10(Math.max(1, magnitude / step)))))
        return "%." + digits + "g"
    }
    function validatePoints(source, stepped = false) {
        if (!source || typeof source.length !== "number" || !Number.isInteger(source.length) || source.length < 0)
            return {points: [], markers: [], finiteCount: 0, gapCount: 0, error: qsTr("The plot data is invalid.")}
        if (source.length > 4096)
            return {points: [], markers: [], finiteCount: 0, gapCount: 0, error: qsTr("The plot accepts at most 4096 display points.")}
        let prepared = [], markers = [], finiteCount = 0, gapCount = 0, previousX = -Infinity
        for (let i = 0; i < source.length; ++i) {
            const point = source[i]
            if (!point || typeof point.x !== "number" || !Number.isFinite(point.x) || point.x < previousX
                || typeof point.y !== "number" || typeof point.valid !== "boolean"
                || (point.valid && !Number.isFinite(point.y)))
                return {points: [], markers: [], finiteCount: 0, gapCount: 0, error: qsTr("The plot data is invalid or out of order.")}
            previousX = point.x
            // At most 8191 renderer vertices from 4096 owned observations.
            // A synthetic corner is display geometry, never an extra sample.
            // Hold up to a recorded gap boundary, then break; never connect
            // from that gap to the following value.
            if (stepped && i > 0 && source[i - 1].valid)
                prepared.push(Qt.point(point.x, source[i - 1].y))
            prepared.push(Qt.point(point.x, point.valid ? point.y : NaN))
            if (point.valid) {
                ++finiteCount
                const beforeGap = i === 0 || !source[i - 1].valid
                const afterGap = i + 1 === source.length || !source[i + 1] || source[i + 1].valid !== true
                if (beforeGap && afterGap)
                    markers.push(Qt.point(point.x, point.y))
            } else {
                if (i === 0 || source[i - 1].valid)
                    ++gapCount
            }
        }
        return {points: prepared, markers: markers, finiteCount: finiteCount, gapCount: gapCount, error: ""}
    }
    function validateTraces(source) {
        const empty = {traces: [], pointCount: 0, finiteCount: 0, gapCount: 0, visibleCount: 0, error: ""}
        if (!source || typeof source.length !== "number" || !Number.isInteger(source.length) || source.length < 0)
            return Object.assign(empty, {error: qsTr("The plot series are invalid.")})
        if (source.length > 16)
            return Object.assign(empty, {error: qsTr("The plot accepts at most 16 selected series.")})
        const seen = new Set()
        let rows = [], pointCount = 0, finiteCount = 0, gapCount = 0, visibleCount = 0
        for (let i = 0; i < source.length; ++i) {
            const row = source[i]
            if (!row || typeof row.key !== "string" || row.key.length === 0 || seen.has(row.key)
                || typeof row.name !== "string" || typeof row.visible !== "boolean"
                || typeof row.color !== "string" || !/^#[0-9a-fA-F]{6}$/.test(row.color)
                || (typeof row.multiplier !== "undefined" && !Number.isFinite(row.multiplier))
                || (typeof row.offset !== "undefined" && !Number.isFinite(row.offset))
                || (typeof row.step !== "undefined" && typeof row.step !== "boolean"))
                return Object.assign(empty, {error: qsTr("The plot series metadata is invalid or duplicated.")})
            seen.add(row.key)
            const values = validatePoints(row.points, row.step === true)
            if (values.error.length > 0)
                return Object.assign(empty, {error: values.error})
            const multiplier = typeof row.multiplier === "number" ? row.multiplier : 1
            const offset = typeof row.offset === "number" ? row.offset : 0
            rows.push({key: row.key, name: row.name,
                       label: typeof row.label === "string" ? row.label : row.name,
                       color: row.color, visible: row.visible, points: values.points, markers: values.markers,
                       step: row.step === true,
                       caption: typeof row.caption === "string" ? row.caption : "", // untranslated: JavaScript type discriminator and empty fallback, not UI copy.
                       multiplier: multiplier, offset: offset, transformed: multiplier !== 1 || offset !== 0})
            if (row.visible) {
                ++visibleCount
                pointCount += values.points.length
                finiteCount += values.finiteCount
                gapCount += values.gapCount
            }
        }
        return {traces: rows, pointCount: pointCount, finiteCount: finiteCount,
                gapCount: gapCount, visibleCount: visibleCount, error: ""}
    }
    function traceCursorRows() {
        if (!traceMode || !currentCursor || !cursorResult.samples
            || typeof cursorResult.samples.length !== "number")
            return []
        let rows = []
        for (const trace of preparedTraces.traces) {
            if (!trace.visible)
                continue
            for (let i = 0; i < Math.min(16, cursorResult.samples.length); ++i) {
                const sample = cursorResult.samples[i]
                if (sample && sample.key === trace.key && typeof sample.text === "string") {
                    rows.push({key: trace.key, name: trace.name, color: trace.color, text: sample.text,
                        transformed: trace.transformed,
                        displayText: typeof sample.displayText === "string" ? sample.displayText : ""})
                    break
                }
            }
        }
        return rows
    }
    function transformText(trace) {
        return "×" + String(trace.multiplier)
            + (trace.offset === 0 ? "" : trace.offset < 0 ? " −" + String(-trace.offset) : " +" + String(trace.offset))
    }
    function transformDescription(trace) {
        return qsTr("Display only: y = %1 × recorded value %2 %3")
            .arg(String(trace.multiplier)).arg(trace.offset < 0 ? "−" : "+").arg(String(Math.abs(trace.offset)))
    }
    function curveDescription(trace) {
        const pieces = []
        if (trace.step)
            pieces.push(qsTr("Step: held between received samples; device transitions between samples are unknown."))
        if (trace.transformed)
            pieces.push(transformDescription(trace))
        if (trace.caption.length)
            pieces.push(trace.caption)
        return pieces.join("\n")
    }
    function traceAt(index) {
        return preparedTraces.traces[index] || {key: "", name: "", label: "", color: "#000000",
            visible: false, points: [], markers: [], step: false, caption: ""}
    }
    // A gap-only path contains no numeric sample. Keeping one in inactive
    // renderer slots avoids Qt Graphs 6.12's empty-line path reuse issue.
    // Fixed slots also avoid its retained ShapePath allocation on remove/add.
    readonly property var emptyPath: [Qt.point(0, NaN)]
    // The legend wraps, so every chip is already in sight.
    function revealLegendItem(item) {
        return
    }
    function updateViewport(minimum, maximum, notify) {
        if (!validBounds || !Number.isFinite(minimum) || !Number.isFinite(maximum) || minimum >= maximum)
            return false
        const fullSpan = xMaximum - xMinimum
        const minimumSpan = Math.min(fullSpan, Math.max(1e-9, fullSpan * 1e-9))
        let span = Math.max(minimumSpan, Math.min(fullSpan, maximum - minimum))
        minimum = Math.max(xMinimum, Math.min(xMaximum - span, minimum))
        maximum = minimum + span
        const changed = minimum !== internals.minimum || maximum !== internals.maximum
        internals.minimum = minimum
        internals.maximum = maximum
        internals.initialized = true
        if (changed)
            invalidateCursor(true)
        if (notify && changed)
            viewportDebounce.restart()
        return true
    }
    function syncBounds() {
        if (!validBounds)
            return
        if (!internals.initialized)
            updateViewport(xMinimum, xMaximum, false)
        else
            updateViewport(internals.minimum, internals.maximum, false)
    }
    function setViewport(minimum, maximum) {
        viewportDebounce.stop()
        return updateViewport(minimum, maximum, false)
    }
    function fit() {
        return updateViewport(xMinimum, xMaximum, true)
    }
    // factor < 1 zooms in; ratio is the pointer's horizontal position (0..1).
    function zoomAt(factor, ratio) {
        if (!canInspect || !Number.isFinite(factor) || factor <= 0 || !Number.isFinite(ratio))
            return false
        ratio = Math.max(0, Math.min(1, ratio))
        const anchor = internals.minimum + (internals.maximum - internals.minimum) * ratio
        const span = (internals.maximum - internals.minimum) * factor
        return updateViewport(anchor - span * ratio, anchor + span * (1 - ratio), true)
    }
    function panBy(seconds) {
        return canInspect && Number.isFinite(seconds)
            && updateViewport(internals.minimum + seconds, internals.maximum + seconds, true)
    }
    function moveCursor(pixelX) {
        if (!canInspect || pointer.width <= 0)
            return
        internals.hoverX = internals.minimum + Math.max(0, Math.min(1, pixelX / pointer.width))
            * (internals.maximum - internals.minimum)
        cursorDebounce.restart()
    }
    function invalidateCursor(requery) {
        if (!internals)
            return
        cursorDebounce.stop()
        internals.requestedCursorToken = ""
        if (requery && plot.cursorVisible && plot.canInspect)
            plot.moveCursor(pointer.mouseX)
    }
    onSourceKeyChanged: {
        if (internals) {
            invalidateCursor(false)
            internals.hoverX = NaN
            internals.initialized = false
            Qt.callLater(syncBounds)
        }
    }
    onPointsChanged: invalidateCursor(true)
    onTracesChanged: invalidateCursor(true)
    onVisibleChanged: {
        if (!visible && internals) {
            viewportDebounce.stop()
            invalidateCursor(false)
        }
    }
    onXMinimumChanged: Qt.callLater(syncBounds)
    onXMaximumChanged: Qt.callLater(syncBounds)
    Component.onCompleted: syncBounds()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Home) {
            fit(); event.accepted = true
        } else if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) {
            zoomAt(0.8, 0.5); event.accepted = true
        } else if (event.key === Qt.Key_Minus) {
            zoomAt(1.25, 0.5); event.accepted = true
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right) {
            panBy((internals.maximum - internals.minimum) * (event.key === Qt.Key_Left ? -0.1 : 0.1))
            event.accepted = true
        }
    }
    Timer {
        id: viewportDebounce
        interval: 100
        onTriggered: {
            if (plot.visible && plot.validBounds)
                plot.viewportRequested(plot.viewportMinimum, plot.viewportMaximum)
        }
    }
    Timer {
        id: cursorDebounce
        interval: 35
        onTriggered: {
            if (!plot.cursorVisible || !plot.canInspect)
                return
            internals.requestedCursorX = internals.hoverX
            internals.nextCursorToken = internals.nextCursorToken >= 2147483646 ? 1 : internals.nextCursorToken + 1
            internals.requestedCursorToken = plot.sourceKey + ":" + internals.nextCursorToken
            plot.cursorRequested(internals.requestedCursorX, internals.requestedCursorToken)
        }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: Type.spacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Type.spacing
            // One series' name and mark, once there is one to show.
            Rectangle {
                visible: !plot.traceMode && plot.hasData
                Layout.preferredWidth: Type.tight * 3
                Layout.preferredHeight: 2
                color: Theme.accent
                Accessible.ignored: true
            }
            Label {
                objectName: "historyPlotSeries"
                visible: !plot.traceMode && plot.hasData
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: plot.seriesName.length ? plot.seriesName : qsTr("History")
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pointSize: Type.body
                color: Theme.textPrimary
            }
            Label {
                visible: !plot.traceMode && plot.step
                text: qsTr("Step")
                font.pointSize: Type.caption
                color: Theme.textSecondary
                ToolTip.visible: stepHover.hovered
                ToolTip.text: qsTr("Held between received samples; device transitions between samples are unknown.")
                HoverHandler { id: stepHover }
            }
            // The legend has a row of its own below; the zoom stays right.
            Item { visible: plot.traceMode; Layout.fillWidth: true }
            // Shown once there is something to zoom.
            IconToolButton {
                objectName: "historyPlotZoomOut"
                visible: plot.hasData
                iconName: "zoomOut"
                text: qsTr("Zoom out")
                shortcutText: qsTr("Minus")
                enabled: plot.canInspect
                onClicked: plot.zoomAt(1.25, 0.5)
            }
            IconToolButton {
                objectName: "historyPlotZoomIn"
                visible: plot.hasData
                iconName: "zoomIn"
                text: qsTr("Zoom in")
                shortcutText: qsTr("Plus")
                enabled: plot.canInspect
                onClicked: plot.zoomAt(0.8, 0.5)
            }
            IconToolButton {
                objectName: "historyPlotFit"
                visible: plot.hasData
                iconName: "fit"
                text: qsTr("Show the full recorded range")
                shortcutText: qsTr("Home")
                enabled: plot.canInspect
                onClicked: plot.fit()
            }
        }
        // Every curve's chip, wrapping onto further lines rather than
        // scrolling: all of them stay in sight and none is cut.
        Flow {
            id: legendEntries
            objectName: "historyPlotLegend"
            visible: plot.traceMode
            Layout.fillWidth: true
            spacing: Type.spacing
            Repeater {
                // Count-based delegates survive equivalent metadata/point updates.
                model: plot.preparedTraces.traces.length
                delegate: Rectangle {
                    id: entry
                    required property int index
                    readonly property var trace: plot.traceAt(index)
                    // Never wider than the legend: a narrow dock elides the name.
                    width: Math.min(entryControls.implicitWidth + Type.tight * 2, legendEntries.width)
                    height: Type.controlHeight
                    radius: Type.radius
                    color: trace.key === plot.focusedKey ? Theme.stateSelectedInactive : "transparent"
                    RowLayout {
                        id: entryControls
                        anchors.fill: parent
                        anchors.leftMargin: Type.tight
                        anchors.rightMargin: Type.tight
                        spacing: Type.tight
                        CheckBox {
                            objectName: "historyTraceVisible_" + entry.index
                            checked: entry.trace.visible
                            Accessible.name: qsTr("Show %1").arg(entry.trace.name)
                            onToggled: plot.traceVisibilityRequested(entry.trace.key, checked)
                            onActiveFocusChanged: if (activeFocus) plot.revealLegendItem(entry)
                        }
                        ToolButton {
                            id: traceAppearance
                            objectName: "historyTraceSettings_" + entry.index
                            Layout.preferredWidth: Type.controlHeight
                            Layout.preferredHeight: Type.controlHeight
                            Accessible.name: qsTr("Curve settings for %1").arg(entry.trace.name)
                            ToolTip.text: qsTr("Curve settings: color, multiplier and offset")
                            ToolTip.visible: hovered || activeFocus
                            onClicked: plot.traceSettingsRequested(entry.trace.key)
                            onActiveFocusChanged: if (activeFocus) plot.revealLegendItem(entry)
                            contentItem: Item {
                                implicitWidth: Type.iconSize
                                implicitHeight: Type.iconSize
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: parent.width
                                    height: 2
                                    color: entry.trace.color
                                }
                            }
                            background: Rectangle {
                                radius: Type.radius
                                color: traceAppearance.down ? Theme.statePressed
                                     : traceAppearance.hovered ? Theme.stateHover : "transparent"
                                border.width: traceAppearance.visualFocus ? 2 : 0
                                border.color: Theme.focusRing
                            }
                        }
                        ToolButton {
                            id: focusTrace
                            objectName: "historyTraceFocus_" + entry.index
                            implicitWidth: Math.min(Type.bodyPixels * 18,
                                implicitContentWidth + leftPadding + rightPadding)
                            text: entry.trace.name
                            Accessible.name: qsTr("Focus %1").arg(text)
                            Accessible.description: plot.curveDescription(entry.trace)
                            onClicked: plot.traceFocusRequested(entry.trace.key)
                            onActiveFocusChanged: if (activeFocus) plot.revealLegendItem(entry)
                            ToolTip.text: entry.trace.label + "\n" + plot.curveDescription(entry.trace) // untranslated: structural newline; the label and description are already localized.
                            ToolTip.visible: hovered || activeFocus
                            background: Rectangle {
                                radius: Type.radius
                                color: focusTrace.down ? Theme.statePressed
                                     : focusTrace.hovered ? Theme.stateHover : "transparent"
                                border.width: focusTrace.visualFocus ? 2 : 0
                                border.color: Theme.focusRing
                            }
                            contentItem: RowLayout {
                                spacing: Type.tight
                                Label {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: focusTrace.text
                                    textFormat: Text.PlainText
                                    font.pointSize: Type.body
                                            color: entry.trace.visible ? Theme.textPrimary : Theme.textSecondary
                                    // A long path keeps both of its ends.
                                    elide: Text.ElideMiddle
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Label {
                                    objectName: "historyTraceStep_" + entry.index
                                    visible: entry.trace.step
                                    text: qsTr("Step")
                                    font.pointSize: Type.caption
                                    color: Theme.textSecondary
                                }
                                Label {
                                    objectName: "historyTraceTransform_" + entry.index
                                    visible: entry.trace.transformed
                                    Layout.maximumWidth: Type.bodyPixels * 10
                                    text: visible ? plot.transformText(entry.trace) : ""
                                    textFormat: Text.PlainText
                                    font.pointSize: Type.caption
                                    color: Theme.textSecondary
                                    elide: Text.ElideRight
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                        ToolButton {
                            id: removeTrace
                            objectName: "historyTraceRemove_" + entry.index
                            text: "×"
                            Accessible.name: qsTr("Remove %1 from plot").arg(entry.trace.name)
                            ToolTip.text: Accessible.name
                            ToolTip.visible: hovered || activeFocus
                            onClicked: plot.traceRemovalRequested(entry.trace.key)
                            onActiveFocusChanged: if (activeFocus) plot.revealLegendItem(entry)
                            background: Rectangle {
                                radius: Type.radius
                                color: removeTrace.down ? Theme.statePressed
                                     : removeTrace.hovered ? Theme.stateHover : "transparent"
                                border.width: removeTrace.visualFocus ? 2 : 0
                                border.color: Theme.focusRing
                            }
                        }
                    }
                }
            }
        }
        Item {
            id: graphArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Type.rowHeight * 6
            Label {
                objectName: "historyPlotValueUnit"
                visible: graphView.visible && plot.axisValueCaption.length > 0
                x: Type.tight
                y: 0
                z: 1
                text: plot.axisValueCaption
                textFormat: Text.PlainText
                font.pointSize: Type.caption
                color: Theme.textSecondary
            }
            GraphsView {
                id: graphView
                readonly property int displayPointCount: plot.traceMode ? plot.preparedTraces.pointCount
                    : plot.inputError.length === 0 ? plot.validated.points.length : 0
                objectName: "historyPlotGraph"
                anchors.fill: parent
                visible: plot.canInspect
                clipPlotArea: true
                dynamicLabelMargins: true
                zoomStyle: GraphsView.ZoomStyle.None
                panStyle: GraphsView.PanStyle.None
                axisX: ValueAxis {
                    id: timeAxis
                    objectName: "historyPlotTimeAxis"
                    // Ticks on round numbers (0, 2, 4 s), anchored on the first
                    // round tick inside the shown range (QtGraphs 6.12 misplaces
                    // an anchor outside it).
                    tickAnchor: tickInterval > 0 ? Math.ceil(min / tickInterval) * tickInterval : min
                    min: plot.validBounds ? plot.viewportMinimum : 0
                    max: plot.validBounds ? plot.viewportMaximum : 1
                    tickInterval: plot.tickStep(max - min, Math.max(2, plot.width / 85))
                    titleText: qsTr("Time from run start (s)")
                    labelDecimals: -1
                }
                axisY: ValueAxis {
                    id: valueAxis
                    objectName: "historyPlotValueAxis"
                    // QtGraphs 6.12 places the value axis's labels apart from its
                    // grid for any other anchor (seen in history-plot-compact):
                    // from its minimum. Round values come with TR-2's labels.
                    tickAnchor: valueAxis.min
                    min: plot.validBounds ? plot.yMinimum : -1
                    max: plot.validBounds ? plot.yMaximum : 1
                    tickInterval: plot.validBounds ? plot.tickStep(plot.yMaximum - plot.yMinimum, 6) : 0.5
                    // The unit reads upright above the axis instead (valueUnit below).
                    titleVisible: false
                    titleText: plot.axisValueCaption
                    labelFormat: plot.axisLabelFormat(min, max, tickInterval)
                    labelDecimals: -1
                }
                theme: GraphsTheme {
                    colorScheme: GraphsTheme.ColorScheme.Dark
                    backgroundVisible: true
                    backgroundColor: Theme.surfaceWindow
                    plotAreaBackgroundColor: Theme.surfaceWindow
                    plotAreaBackgroundVisible: true
                    labelTextColor: Theme.textSecondary
                    axisXLabelFont.pointSize: Type.caption
                    axisYLabelFont.pointSize: Type.caption
                    grid.mainColor: Theme.outlineVariant
                    grid.subColor: Theme.outlineVariant
                    grid.mainWidth: 0.7
                    grid.subWidth: 0.5
                    axisX.mainColor: Theme.outline
                    axisX.subColor: Theme.outlineVariant
                    axisX.mainWidth: 0.8
                    axisY.mainColor: Theme.outline
                    axisY.subColor: Theme.outlineVariant
                    axisY.mainWidth: 0.8
                }
                // Keep the original series objects for the entire plot lifetime.
                // Consumers may hold them while the point payload changes.
                LineSeries {
                    id: legacyLine
                    objectName: "historyPlotLine"
                    name: plot.seriesName
                    color: Theme.accent
                    visible: !plot.traceMode && plot.inputError.length === 0
                    width: 1.8
                    values: !plot.traceMode && visible && plot.validated.points.length > 0
                        ? plot.validated.points : plot.emptyPath
                }
                ScatterSeries {
                    id: legacySamples
                    objectName: "historyPlotIsolatedSamples"
                    name: plot.seriesName
                    color: Theme.accent
                    visible: !plot.traceMode && plot.inputError.length === 0
                    values: visible ? plot.validated.markers : []
                }
            }
            Instantiator {
                model: 16
                delegate: LineSeries {
                    id: traceLine
                    required property int index
                    readonly property var trace: plot.traceAt(index)
                    objectName: "historyPlotTraceLine_" + index
                    name: trace.name
                    color: trace.color
                    visible: trace.visible && plot.inputError.length === 0
                    width: trace.key === plot.focusedKey ? 2.6 : 1.8
                    values: visible && trace.points.length > 0 ? trace.points : plot.emptyPath
                }
                onObjectAdded: (index, object) => graphView.addSeries(object)
                onObjectRemoved: (index, object) => {
                    if (graphView && graphView.hasSeries(object)) graphView.removeSeries(object)
                }
            }
            Instantiator {
                model: 16
                delegate: ScatterSeries {
                    id: traceSamples
                    required property int index
                    readonly property var trace: plot.traceAt(index)
                    objectName: "historyPlotTraceSamples_" + index
                    name: trace.name
                    color: trace.color
                    visible: trace.visible && plot.inputError.length === 0
                    values: visible ? trace.markers : []
                }
                onObjectAdded: (index, object) => graphView.addSeries(object)
                onObjectRemoved: (index, object) => {
                    if (graphView && graphView.hasSeries(object)) graphView.removeSeries(object)
                }
            }
            MouseArea {
                id: pointer
                objectName: "historyPlotPointer"
                x: plot.renderer ? plot.renderer.x + plot.renderer.plotArea.x : 0
                y: plot.renderer ? plot.renderer.y + plot.renderer.plotArea.y : 0
                width: plot.renderer ? plot.renderer.plotArea.width : 0
                height: plot.renderer ? plot.renderer.plotArea.height : 0
                enabled: plot.canInspect
                hoverEnabled: true
                preventStealing: true
                acceptedButtons: Qt.LeftButton
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.CrossCursor
                onPressed: mouse => {
                    plot.forceActiveFocus(Qt.MouseFocusReason)
                    internals.pressX = mouse.x
                    internals.pressMinimum = plot.viewportMinimum
                    internals.pressMaximum = plot.viewportMaximum
                    cursorDebounce.stop()
                }
                onPositionChanged: mouse => {
                    if (pressed && width > 0) {
                        const delta = (internals.pressX - mouse.x) / width
                            * (internals.pressMaximum - internals.pressMinimum)
                        plot.updateViewport(internals.pressMinimum + delta, internals.pressMaximum + delta, true)
                    } else {
                        plot.moveCursor(mouse.x)
                    }
                }
                onReleased: mouse => plot.moveCursor(mouse.x)
                onExited: cursorDebounce.stop()
                onWheel: wheel => {
                    const delta = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y
                    if (delta !== 0 && width > 0)
                        plot.zoomAt(Math.pow(0.998, delta), wheel.x / width)
                    wheel.accepted = true
                }
            }
            Rectangle {
                objectName: "historyPlotCrosshair"
                visible: plot.cursorVisible && plot.canInspect && Number.isFinite(plot.crosshairX)
                    && plot.crosshairX >= plot.viewportMinimum && plot.crosshairX <= plot.viewportMaximum
                x: pointer.x + (plot.crosshairX - plot.viewportMinimum)
                    / (plot.viewportMaximum - plot.viewportMinimum) * pointer.width
                y: pointer.y
                width: 1
                height: pointer.height
                color: Theme.textMuted
                Accessible.ignored: true
            }
            Label {
                objectName: "historyPlotEmpty"
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 2 * Type.groupSpacing)
                visible: plot.errorText.length > 0 || plot.inputError.length > 0 || !plot.hasData
                text: plot.errorText.length ? plot.errorText : plot.inputError.length ? plot.inputError
                    : plot.traceMode && plot.preparedTraces.visibleCount === 0
                        ? qsTr("All curves are hidden. Select a checkbox in the legend to show one.")
                    : plot.loading ? qsTr("Loading history…") : plot.emptyText
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pointSize: Type.body
                color: plot.errorText.length || plot.inputError.length ? Theme.error : Theme.textSecondary
            }
        }
        Item {
            Layout.fillWidth: true
            // The cursor's time, then two curves before the readout scrolls.
            Layout.preferredHeight: Type.rowHeight * (plot.traceMode ? 3 : 1)
            Label {
                objectName: "historyPlotCursor"
                anchors.fill: parent
                visible: !sampleReadout.visible
                text: plot.cursorVisible && plot.canInspect ? plot.cursorCaption
                    : plot.hasData ? plot.gapCount === 0 ? qsTr("Wheel to zoom · drag to pan")
                        : plot.gapCount === 1 ? qsTr("Wheel to zoom · drag to pan · 1 gap")
                        : qsTr("Wheel to zoom · drag to pan · %L1 gaps").arg(plot.gapCount)
                    // Without data the empty text in the middle says it once.
                    : ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pointSize: Type.caption
                color: Theme.textSecondary
                ToolTip.visible: hoverFooter.hovered && truncated
                ToolTip.text: text
                HoverHandler { id: hoverFooter }
            }
            Flickable {
                id: sampleReadout
                objectName: "historyPlotCursorSamples"
                anchors.fill: parent
                // Keep the last exact readout available when the pointer leaves
                // the graph, so its scrollbars and keyboard remain usable.
                visible: plot.traceMode && plot.canInspect && plot.currentCursor && plot.cursorSamples.length > 0
                contentWidth: Math.max(width, sampleRows.implicitWidth)
                contentHeight: sampleRows.height
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                activeFocusOnTab: visible
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Exact recorded values at the cursor")
                ScrollBar.vertical: ScrollBar {
                    objectName: "historyCursorVerticalScroll"
                    policy: sampleReadout.contentHeight > sampleReadout.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                }
                ScrollBar.horizontal: ScrollBar {
                    objectName: "historyCursorHorizontalScroll"
                    policy: sampleReadout.contentWidth > sampleReadout.width ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                        contentY = Math.max(0, Math.min(Math.max(0, contentHeight - height),
                            contentY + (event.key === Qt.Key_Up ? -Type.rowHeight : Type.rowHeight)))
                        event.accepted = true
                    } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right) {
                        contentX = Math.max(0, Math.min(Math.max(0, contentWidth - width),
                            contentX + (event.key === Qt.Key_Left ? -Type.rowHeight : Type.rowHeight)))
                        event.accepted = true
                    }
                }
                Column {
                    id: sampleRows
                    Label {
                        objectName: "historyPlotCursorTime"
                        visible: plot.cursorTimeText.length > 0
                        height: visible ? Type.rowHeight : 0
                        verticalAlignment: Text.AlignVCenter
                        text: plot.cursorTimeText
                        textFormat: Text.PlainText
                        font.family: Type.fixedFamily
                        font.pointSize: Type.caption
                        color: Theme.textSecondary
                    }
                    Repeater {
                        model: plot.cursorSamples
                        delegate: Row {
                            id: sampleRow
                            required property var modelData
                            required property int index
                            height: Type.rowHeight
                            spacing: Type.spacing
                            Rectangle {
                                width: Type.iconSize
                                height: 2
                                anchors.verticalCenter: parent.verticalCenter
                                color: sampleRow.modelData.color
                                Accessible.ignored: true
                            }
                            Label {
                                objectName: "historyPlotCursorSample_" + sampleRow.index
                                readonly property string fullText: qsTr("%1: %2")
                                    .arg(sampleRow.modelData.name).arg(sampleRow.modelData.text)
                                    + (sampleRow.modelData.transformed && sampleRow.modelData.displayText.length > 0
                                       ? qsTr("\nDisplay: %1").arg(sampleRow.modelData.displayText) : "")
                                // Keep the strip one line per series; exact raw/status
                                // details remain available without overlapping another row.
                                text: fullText.split("\n")[0] // untranslated: newline delimiter, not displayed language
                                    + (sampleRow.modelData.transformed && sampleRow.modelData.displayText.length > 0
                                       ? qsTr(" · display %1").arg(sampleRow.modelData.displayText) : "")
                                textFormat: Text.PlainText
                                font.pointSize: Type.caption
                                color: Theme.textPrimary
                                height: sampleRow.height
                                verticalAlignment: Text.AlignVCenter
                                Accessible.name: fullText
                                ToolTip.text: fullText
                                ToolTip.visible: sampleHover.hovered
                                HoverHandler { id: sampleHover }
                            }
                        }
                    }
                }
            }
            Rectangle {
                anchors.fill: sampleReadout
                visible: sampleReadout.visible && sampleReadout.activeFocus
                color: "transparent"
                border.width: 2
                border.color: Theme.focusRing
                Accessible.ignored: true
            }
        }
    }
}
