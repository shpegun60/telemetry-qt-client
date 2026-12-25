// The Trend's + Value (TR-2): the values recorded in the run shown, a filter
// over them, a tick on each one plotted; ticking one plots it, unticking
// takes it off. At most 16. "From another run..." goes on from there: a run
// of the recording, then its values, drawn beside this run's curves with the
// run's start as the chip's suffix; not while every run is shown (TR-4),
// where each value is drawn across them all already. MIT.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Button {
    id: add
    objectName: "trendAddValue"
    required property var history
    readonly property var plotted: history.traces ? history.traces.plotted : []
    readonly property int limit: 16
    // What the last tick could not do, until the popup closes.
    property string refusal: ""
    // 0: this run's values; 1: the other runs; 2: the values of run `source`.
    property int stage: 0
    property int source: -1
    // The runs that can be overlaid: another one, with readings.
    readonly property var otherRuns: {
        const out = []
        for (let i = 0; i < history.runs.length; ++i)
            if (i !== history.runIndex && history.runs[i].any)
                out.push({index: i, run: history.runs[i]})
        return out
    }
    flat: true
    focusPolicy: Qt.TabFocus
    text: qsTr("+ Value")
    enabled: history.values.length > 0
    Accessible.name: qsTr("Add a value")
    Accessible.description: tip
    readonly property string tip: qsTr("Add a value recorded in this run (%1 of %2 plotted)").arg(plotted.length).arg(limit)
    ToolTip.visible: hovered && !values.visible
    ToolTip.delay: 700
    ToolTip.text: tip
    onClicked: values.opened ? values.close() : values.open()
    // The keyboard goes with the stage: to the filter over its values, or to the runs.
    function show(next) {
        refusal = ""
        stage = next
        if (next === 1) {
            otherList.currentIndex = 0
            otherList.forceActiveFocus(Qt.PopupFocusReason)
        } else {
            filter.forceActiveFocus(Qt.PopupFocusReason)
        }
    }
    function chooseRun(index) {
        if (index < 0 || index >= otherRuns.length)
            return
        source = otherRuns[index].index
        show(2)
    }

    Popup {
        id: values
        objectName: "trendValuePopup"
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        y: add.height
        width: Math.min(420, (Overlay.overlay ? Overlay.overlay.width : 420) - 2 * Type.padding)
        margins: Type.padding
        padding: Type.tight
        focus: true
        background: Rectangle {
            color: Theme.surface
            radius: Type.radius
            border.color: Theme.outline
        }
        onOpened: {
            filter.text = ""
            add.show(0)
        }
        contentItem: ColumnLayout {
            spacing: Type.tight
            // Back from the other runs, and which run's values these are.
            RowLayout {
                objectName: "trendOtherHeader"
                visible: add.stage > 0
                Layout.fillWidth: true
                spacing: Type.tight
                Button {
                    objectName: "trendOtherBack"
                    flat: true
                    text: qsTr("‹ Back")
                    Accessible.name: qsTr("Back to the values of this run")
                    onClicked: {
                        filter.text = ""
                        add.show(add.stage === 2 && add.otherRuns.length > 1 ? 1 : 0)
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: add.stage === 1 ? qsTr("Values from another run")
                        : add.source >= 0 && add.source < add.history.runs.length ? add.history.runs[add.source].title : ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.bold: true
                    color: Theme.textPrimary
                }
            }
            ListView {
                id: otherList
                objectName: "trendOtherRuns"
                visible: add.stage === 1
                Layout.fillWidth: true
                Layout.preferredHeight: add.stage === 1 ? Math.min(contentHeight, Type.rowHeight * 2 * 8) : 0
                clip: true
                model: add.otherRuns
                activeFocusOnTab: true
                keyNavigationEnabled: true
                Keys.onReturnPressed: add.chooseRun(currentIndex)
                Keys.onEnterPressed: add.chooseRun(currentIndex)
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: otherList.contentHeight > otherList.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Other runs of this recording")
                delegate: ItemDelegate {
                    id: other
                    required property var modelData
                    required property int index
                    objectName: "trendOtherRun_" + index
                    width: ListView.view.width
                    // The run the keys are on has the frame the start card's rows have.
                    highlighted: ListView.isCurrentItem && ListView.view.activeFocus
                    background: Rectangle {
                        implicitHeight: 40 // as the runs of the run picker, Basic's own
                        radius: Type.radius
                        color: other.down ? Theme.statePressed : "transparent"
                        border.width: other.highlighted ? 2 : 0
                        border.color: Theme.focusRing
                    }
                    padding: Type.tight
                    leftPadding: Type.padding
                    contentItem: ColumnLayout {
                        spacing: 0
                        Text {
                            Layout.fillWidth: true
                            text: other.modelData.run.title
                            elide: Text.ElideRight
                            color: Theme.textPrimary
                            Accessible.ignored: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: other.modelData.run.detail
                            elide: Text.ElideRight
                            font.pointSize: Type.caption
                            color: Theme.textMuted
                            Accessible.ignored: true
                        }
                    }
                    Accessible.name: other.modelData.run.title + ", " + other.modelData.run.detail
                    Accessible.description: other.modelData.run.tooltip
                    onClicked: add.chooseRun(other.index)
                }
            }
            TextField {
                id: filter
                objectName: "trendValueFilter"
                Layout.fillWidth: true
                visible: add.stage !== 1
                placeholderText: qsTr("Filter values")
                selectByMouse: true
                Accessible.name: qsTr("Filter the recorded values")
                Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason)
            }
            ListView {
                id: list
                objectName: "trendValues"
                visible: add.stage !== 1
                Layout.fillWidth: true
                Layout.preferredHeight: add.stage === 1 ? 0 : Math.min(contentHeight, Type.rowHeight * 12)
                clip: true
                // One Tab stop however many values: the arrows go through them.
                activeFocusOnTab: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                Accessible.role: Accessible.List
                Accessible.name: add.stage === 2 ? qsTr("Values recorded in the other run") : qsTr("Values recorded in this run")
                model: {
                    // Rows only while the list is shown: every change of what is
                    // plotted makes them again, and a resize fits every row's
                    // path again - work a closed list did for nothing, enough to
                    // hold the Trend's header back from folding in a narrow dock.
                    if (!values.visible)
                        return []
                    const words = filter.text.trim().toLowerCase()
                    // The plotted ones are read here so the ticks follow them.
                    const plotted = add.plotted
                    // Another run's values may be read first: they are here when runs says so.
                    const runs = add.history.runs
                    const all = add.stage === 2 && runs.length > 0 ? add.history.valuesOf(add.source) : add.history.values
                    return words.length === 0 || plotted.length < 0 ? all
                                              : all.filter(value => value.path.toLowerCase().indexOf(words) >= 0)
                }
                delegate: CheckBox {
                    id: value
                    required property var modelData
                    required property int index
                    objectName: "trendValue_" + index
                    width: ListView.view.width
                    focusPolicy: Qt.ClickFocus
                    // Come to by an arrow, it has the frame Tab gives.
                    onActiveFocusChanged: if (activeFocus && focusReason === Qt.OtherFocusReason) focusReason = Qt.TabFocusReason
                    // What the value is called on the Trend: another run's carries
                    // the run's start ("measure.Voltage \u00b7 18:02").
                    readonly property string key: modelData.key !== undefined ? modelData.key : modelData.path
                    text: modelData.path
                    checked: add.plotted.indexOf(key) >= 0
                    enabled: checked || add.plotted.length < add.limit
                    // The path as every panel shows it (NT-1): the prefix muted,
                    // the leaf bright, whole segments dropped when room is short
                    // so that phaseA/H3 and phaseB/H3 still read apart.
                    contentItem: Item {
                        implicitWidth: valuePath.implicitWidth + valuePath.x
                        implicitHeight: valuePath.implicitHeight
                        PathLabel {
                            id: valuePath
                            objectName: "trendValuePath"
                            // The style's box and its gap. Not value.indicator: a
                            // contentItem that reads another deferred part while it
                            // is being made leaves Qt counting a creation that never
                            // ends, warned about when the engine goes.
                            x: Type.checkSize + value.spacing
                            width: Math.max(0, parent.width - x)
                            anchors.verticalCenter: parent.verticalCenter
                            font: value.font
                            path: value.modelData.path
                            leafColor: value.enabled ? Theme.textPrimary : Theme.textDisabled
                            prefixColor: value.enabled ? Theme.textMuted : Theme.textDisabled
                        }
                    }
                    Accessible.name: key
                    Accessible.description: modelData.states ? qsTr("A state, drawn in a lane") : ""
                    onToggled: {
                        if (checked) {
                            const why = add.stage === 2 ? add.history.addFromRun(add.source, modelData.path)
                                                        : add.history.add(modelData.path)
                            add.refusal = why
                        } else {
                            add.history.remove(value.key)
                            add.refusal = ""
                        }
                        // The traces say what is plotted, not the click.
                        checked = Qt.binding(() => add.plotted.indexOf(value.key) >= 0)
                    }
                }
            }
            Rectangle {
                visible: add.stage === 0 && !add.history.allRuns
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.outlineVariant
            }
            Button {
                objectName: "trendFromAnotherRun"
                visible: add.stage === 0 && !add.history.allRuns
                Layout.alignment: Qt.AlignLeft
                flat: true
                enabled: add.otherRuns.length > 0
                text: qsTr("From another run\u2026")
                Accessible.description: enabled ? qsTr("Plot a value recorded in an earlier run beside this run's")
                                                : qsTr("This recording has no other run with readings")
                onClicked: {
                    // One other run: straight to its values.
                    if (add.otherRuns.length === 1) {
                        filter.text = ""
                        add.chooseRun(0)
                    } else {
                        add.show(1)
                    }
                }
            }
            Label {
                objectName: "trendValuesNone"
                visible: add.stage !== 1 && list.count === 0
                Layout.fillWidth: true
                leftPadding: Type.tight
                textFormat: Text.PlainText
                text: add.stage === 2 && filter.text.length === 0 && add.history.busy ? qsTr("Reading the values of that run…")
                    : add.stage === 2 && filter.text.length === 0 && add.history.problem.length > 0 ? add.history.problem
                    : qsTr("No recorded value matches.")
                color: Theme.textSecondary
                wrapMode: Text.Wrap
            }
            Label {
                objectName: "trendValueRefusal"
                visible: add.refusal.length > 0
                Layout.fillWidth: true
                leftPadding: Type.tight
                text: add.refusal
                textFormat: Text.PlainText
                color: Theme.warning
                wrapMode: Text.Wrap
            }
            Label {
                objectName: "trendCatalogLimited"
                visible: add.history.catalogLimited
                Layout.fillWidth: true
                leftPadding: Type.tight
                text: add.history.allRuns
                      ? qsTr("Values that only older runs have may be missing here. Choose such a run to see all of its values.")
                      : qsTr("This recording has more than can be listed here; what is missing is still in the file.")
                color: Theme.textMuted
                font.pointSize: Type.caption
                wrapMode: Text.Wrap
            }
        }
    }
}
