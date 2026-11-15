// The Trend's + Value (TR-2): the values recorded in the run shown, a filter
// over them, a tick on each one plotted; ticking one plots it, unticking
// takes it off. At most 16. MIT.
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
    onClicked: values.open()

    Popup {
        id: values
        objectName: "trendValuePopup"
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
            add.refusal = ""
            filter.text = ""
            filter.forceActiveFocus(Qt.PopupFocusReason)
        }
        contentItem: ColumnLayout {
            spacing: Type.tight
            TextField {
                id: filter
                objectName: "trendValueFilter"
                Layout.fillWidth: true
                placeholderText: qsTr("Filter values")
                selectByMouse: true
                Accessible.name: qsTr("Filter the recorded values")
                Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason)
            }
            ListView {
                id: list
                objectName: "trendValues"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, Type.rowHeight * 12)
                clip: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Values recorded in this run")
                model: {
                    const words = filter.text.trim().toLowerCase()
                    return words.length === 0 ? add.history.values
                                              : add.history.values.filter(value => value.path.toLowerCase().indexOf(words) >= 0)
                }
                delegate: CheckBox {
                    id: value
                    required property var modelData
                    required property int index
                    objectName: "trendValue_" + index
                    width: ListView.view.width
                    text: modelData.path
                    checked: add.plotted.indexOf(modelData.path) >= 0
                    enabled: checked || add.plotted.length < add.limit
                    Accessible.name: modelData.path
                    Accessible.description: modelData.states ? qsTr("A state, drawn in a lane") : ""
                    onToggled: {
                        if (checked) {
                            const why = add.history.add(modelData.path)
                            add.refusal = why
                        } else {
                            add.history.remove(modelData.path)
                            add.refusal = ""
                        }
                        // The traces say what is plotted, not the click.
                        checked = Qt.binding(() => add.plotted.indexOf(value.modelData.path) >= 0)
                    }
                }
            }
            Label {
                objectName: "trendValuesNone"
                visible: list.count === 0
                Layout.fillWidth: true
                leftPadding: Type.tight
                text: qsTr("No recorded value matches.")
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
                text: qsTr("Only the newest 4,096 recorded series are listed.")
                color: Theme.textMuted
                font.pointSize: Type.caption
                wrapMode: Text.Wrap
            }
        }
    }
}
