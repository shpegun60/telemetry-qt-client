// Where to connect: the chosen method and its target, opening a panel with
// Recent and every method's own settings form. Readable but closed while
// connected. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import TelemetryControls
import "Format.js" as Format

Basic.Button {
    id: selector
    required property QtObject controller
    readonly property bool panelOpen: connectionPanel.opened
    // Where the focus goes when the panel opens: "", "first" or "form".
    property string panelFocus: ""

    objectName: "connectionSelector"
    implicitHeight: 30
    leftPadding: 10
    rightPadding: 10
    focusPolicy: Qt.StrongFocus
    text: controller.linkBusy ? controller.activeText : controller.recoveryPending ? controller.recoveryText
        : controller.selectionText
    onClicked: {
        if (connectionPanel.opened)
            connectionPanel.close()
        else if (!controller.linkBusy)
            open(selector.visualFocus ? "first" : "")
    }
    contentItem: RowLayout {
        spacing: 6
        Label {
            objectName: "selectionText"
            text: selector.text
            color: selector.controller.linkBusy ? "#9fb0c3" : "#e8edf5"
            elide: Text.ElideRight
            textFormat: Text.PlainText
            Layout.fillWidth: true
        }
        Label { text: "▾"; color: selector.controller.linkBusy ? "#4a5a6c" : "#9fb0c3" }
    }
    background: Rectangle {
        radius: 6
        color: selector.controller.linkBusy ? "#151d28" : selector.down ? "#2a3c52" : "#17202b"
        border.color: selector.visualFocus ? "#6fd4bf" : selector.controller.linkBusy ? "#2a3646" : "#647f9e"
        border.width: 1
    }
    ToolTip.visible: hovered
    ToolTip.text: controller.linkBusy ? controller.activeText + "\nDisconnect to choose another device."
                : controller.selectionProblem.length > 0 ? controller.selectionProblem
                : "Choose where to connect"

    function open(focusTarget) {
        if (controller.linkBusy)
            return false
        panelFocus = focusTarget || ""
        if (connectionPanel.opened)
            focusPanel()
        else
            connectionPanel.open()
        return true
    }
    function methodHint(method) {
        return method.deviceWindow.toString().length > 0
            ? method.description + ". While connected, Device › " + method.deviceWindowTitle + "… opens its settings."
            : method.description + "."
    }
    function loadMethodForm() {
        const form = controller.selectedMethod ? controller.selectedMethod.settingsForm.toString() : ""
        if (form.length === 0)
            methodForm.source = ""
        else
            methodForm.setSource(form, { settings: controller.selectedSettings })
    }
    // Called once the panel is open and its form built.
    function focusPanel() {
        const target = panelFocus
        panelFocus = ""
        if (target === "first" && panelRecent.count > 0)
            panelRecent.itemAt(0).forceActiveFocus(Qt.TabFocusReason)
        else if (target.length > 0 && methodForm.status === Loader.Ready && methodForm.item.focusFirst)
            methodForm.item.focusFirst()
    }

    Connections {
        target: selector.controller
        function onSelected() {
            if (connectionPanel.opened)
                selector.loadMethodForm()
        }
        function onPanelRequested(focusTarget) { selector.open(focusTarget) }
    }
    Connections {
        target: methodForm.item
        ignoreUnknownSignals: true
        function onEdited(settings) { selector.controller.setSettings(settings) }
        function onSubmitted() {
            if (selector.controller.selectionProblem.length > 0)
                return
            connectionPanel.close()
            selector.controller.connectSelected()
        }
    }

    Basic.Popup {
        id: connectionPanel
        objectName: "connectionPanel"
        y: selector.height + 4
        width: 480
        padding: 12
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onOpened: {
            selector.loadMethodForm()
            selector.focusPanel()
        }
        background: Rectangle { color: "#17202b"; border.color: "#647f9e"; radius: 8 }
        contentItem: ColumnLayout {
            spacing: 4
            Label {
                visible: selector.controller.recentShown.length > 0
                text: "RECENT"
                color: "#8597ab"
                font.pixelSize: 11
                font.bold: true
            }
            Repeater {
                id: panelRecent
                model: selector.controller.recentShown
                delegate: ListRow {
                    id: recentRow
                    required property var modelData
                    required property int index
                    objectName: "panelRecent_" + index
                    text: selector.controller.methodById(modelData.method).title + " " + modelData.label
                    enabled: !selector.controller.recoveryPending
                             || selector.controller.isLastAttempt(modelData.method, modelData.settings)
                    Layout.fillWidth: true
                    contentItem: RowLayout {
                        spacing: 8
                        Label {
                            text: selector.controller.methodById(recentRow.modelData.method).title
                            color: "#8597ab"
                            elide: Text.ElideRight
                            Layout.preferredWidth: 96
                        }
                        Label {
                            text: recentRow.modelData.label
                            color: "#e8edf5"
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        Label { text: Format.whenText(recentRow.modelData.time); color: "#8597ab" }
                    }
                    onClicked: {
                        selector.controller.select(modelData.method, modelData.settings)
                        connectionPanel.close()
                    }
                    onDoubleClicked: activated()
                    onActivated: {
                        selector.controller.select(modelData.method, modelData.settings)
                        connectionPanel.close()
                        selector.controller.connectSelected()
                    }
                }
            }
            Label {
                text: "NEW CONNECTION"
                color: "#8597ab"
                font.pixelSize: 11
                font.bold: true
                Layout.topMargin: selector.controller.recentShown.length > 0 ? 8 : 0
            }
            RowLayout {
                spacing: 12
                Layout.fillWidth: true
                ColumnLayout {
                    spacing: 2
                    Layout.preferredWidth: 150
                    Layout.alignment: Qt.AlignTop
                    Repeater {
                        model: selector.controller.methods
                        delegate: ListRow {
                            id: methodRow
                            required property var modelData
                            objectName: "panelMethod_" + modelData.id
                            text: modelData.title
                            enabled: !selector.controller.recoveryPending
                                     || modelData.id === selector.controller.lastAttempt.method
                            highlighted: selector.controller.selectedId === modelData.id
                            Layout.fillWidth: true
                            onClicked: selector.controller.select(modelData.id, null)
                            // Enter on a method: into its form, or connect when it has none.
                            onActivated: {
                                selector.controller.select(modelData.id, null)
                                if (methodForm.status === Loader.Ready && methodForm.item.focusFirst)
                                    methodForm.item.focusFirst()
                                else if (selector.controller.selectionProblem.length === 0) {
                                    connectionPanel.close()
                                    selector.controller.connectSelected()
                                }
                            }
                            contentItem: Label {
                                text: methodRow.modelData.title
                                color: methodRow.highlighted ? "#ffffff" : "#c3cddd"
                                font.bold: methodRow.highlighted
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
                ColumnLayout {
                    spacing: 8
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Label {
                        visible: methodForm.status !== Loader.Ready
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: "#9fb0c3"
                        text: selector.controller.selectedMethod
                              ? selector.methodHint(selector.controller.selectedMethod) : ""
                    }
                    Loader {
                        id: methodForm
                        objectName: "methodForm"
                        Layout.fillWidth: true
                    }
                    Label {
                        objectName: "selectionProblem"
                        visible: selector.controller.selectionProblem.length > 0 && methodForm.status === Loader.Ready
                        text: selector.controller.selectionProblem
                        color: "#e0a84a"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
