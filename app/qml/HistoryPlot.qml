// Host-only Qt Graphs history renderer. No Session, polling or raw-value conversion. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtGraphs
import Telemetry.UX

Pane {
    id: plot
    objectName: "historyPlot"
    required property string sourceKey
    property var points: []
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
    readonly property var renderer: graphView
    readonly property bool rendererReady: graphView.width > 0 && graphView.height > 0
    readonly property real viewportMinimum: internals.minimum
    readonly property real viewportMaximum: internals.maximum
    readonly property int plottedPointCount: renderer ? renderer.displayPointCount : 0
    readonly property int validPointCount: validated.finiteCount
    readonly property int gapCount: validated.gapCount
    readonly property bool cursorVisible: visible && pointer.containsMouse && !pointer.pressed
    readonly property real requestedCursorX: internals.requestedCursorX
    readonly property string requestedCursorToken: internals.requestedCursorToken
    readonly property string inputError: !validBounds ? qsTr("The plot range is invalid.") : validated.error
    readonly property bool validBounds: Number.isFinite(xMinimum) && Number.isFinite(xMaximum)
        && xMinimum < xMaximum && Number.isFinite(xMaximum - xMinimum)
        && Number.isFinite(yMinimum) && Number.isFinite(yMaximum) && yMinimum < yMaximum
        && Number.isFinite(yMaximum - yMinimum)
    readonly property var validated: validatePoints(points)
    readonly property bool canInspect: inputError.length === 0 && errorText.length === 0 && validated.points.length > 0
    readonly property bool hasData: inputError.length === 0 && errorText.length === 0 && validated.finiteCount > 0
    readonly property bool currentCursor: cursorResult !== null
        && typeof cursorResult === "object" && Number.isFinite(cursorResult.requestX)
        && cursorResult.requestX === internals.requestedCursorX
        && internals.requestedCursorToken.length > 0 && cursorResult.token === internals.requestedCursorToken
    readonly property string cursorCaption: !currentCursor ? qsTr("Looking up sample...")
        : (cursorResult.state === "value" || cursorResult.state === "gap")
            && typeof cursorResult.text === "string" && cursorResult.text.length > 0 ? cursorResult.text
        : cursorResult.state === "gap" ? qsTr("No value at this time (gap)") : qsTr("No sample at this time")
    readonly property real crosshairX: currentCursor && Number.isFinite(cursorResult.sampleX)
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
    function validatePoints(source) {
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
            Rectangle {
                Layout.preferredWidth: Type.tight * 3
                Layout.preferredHeight: 2
                color: Theme.accent
                Accessible.ignored: true
            }
            Label {
                objectName: "historyPlotSeries"
                Layout.fillWidth: true
                text: plot.seriesName.length ? plot.seriesName : qsTr("History")
                elide: Text.ElideRight
                font.pointSize: Type.body
                color: Theme.textPrimary
            }
            Button {
                objectName: "historyPlotZoomOut"
                Layout.preferredWidth: Type.controlHeight * 1.4
                Layout.minimumWidth: Type.controlHeight
                text: "-"
                Accessible.name: qsTr("Zoom out")
                ToolTip.text: qsTr("Zoom out (minus)")
                ToolTip.visible: hovered
                enabled: plot.canInspect
                onClicked: plot.zoomAt(1.25, 0.5)
            }
            Button {
                objectName: "historyPlotZoomIn"
                Layout.preferredWidth: Type.controlHeight * 1.4
                Layout.minimumWidth: Type.controlHeight
                text: "+"
                Accessible.name: qsTr("Zoom in")
                ToolTip.text: qsTr("Zoom in (plus)")
                ToolTip.visible: hovered
                enabled: plot.canInspect
                onClicked: plot.zoomAt(0.8, 0.5)
            }
            Button {
                objectName: "historyPlotFit"
                Layout.preferredWidth: Math.max(implicitContentWidth + leftPadding + rightPadding, Type.controlHeight * 2)
                text: qsTr("Fit")
                ToolTip.text: qsTr("Show the full recorded range (Home)")
                ToolTip.visible: hovered
                enabled: plot.canInspect
                onClicked: plot.fit()
            }
        }
        Item {
            id: graphArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Type.rowHeight * 6
            GraphsView {
                id: graphView
                readonly property int displayPointCount: series.count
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
                    tickAnchor: timeAxis.min
                    min: plot.validBounds ? plot.viewportMinimum : 0
                    max: plot.validBounds ? plot.viewportMaximum : 1
                    tickInterval: plot.tickStep(max - min, Math.max(2, plot.width / 85))
                    titleText: qsTr("Time from run start (s)")
                    labelDecimals: -1
                }
                axisY: ValueAxis {
                    id: valueAxis
                    objectName: "historyPlotValueAxis"
                    tickAnchor: valueAxis.min
                    min: plot.validBounds ? plot.yMinimum : -1
                    max: plot.validBounds ? plot.yMaximum : 1
                    tickInterval: plot.validBounds ? plot.tickStep(plot.yMaximum - plot.yMinimum, 6) : 0.5
                    titleText: plot.valueUnit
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
                LineSeries {
                    id: series
                    objectName: "historyPlotLine"
                    name: plot.seriesName
                    color: Theme.accent
                    width: 1.8
                    values: plot.inputError.length === 0 ? plot.validated.points : []
                }
                ScatterSeries {
                    objectName: "historyPlotIsolatedSamples"
                    color: Theme.accent
                    values: plot.inputError.length === 0 ? plot.validated.markers : []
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
                    : plot.loading ? qsTr("Loading history...") : plot.emptyText
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pointSize: Type.body
                color: plot.errorText.length || plot.inputError.length ? Theme.error : Theme.textSecondary
            }
        }
        Label {
            objectName: "historyPlotCursor"
            Layout.fillWidth: true
            text: plot.cursorVisible && plot.canInspect ? plot.cursorCaption
                : plot.hasData ? plot.gapCount === 1 ? qsTr("Wheel to zoom | drag to pan | 1 gap")
                    : qsTr("Wheel to zoom | drag to pan | %1 gaps").arg(plot.gapCount)
                : qsTr("History remains available while the device is disconnected.")
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pointSize: Type.caption
            color: Theme.textSecondary
            ToolTip.visible: hoverFooter.hovered && truncated
            ToolTip.text: text
            HoverHandler { id: hoverFooter }
        }
    }
}
