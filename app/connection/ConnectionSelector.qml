// Where to connect: the chosen method and its target, opening a panel with
// Recent and every method's own settings form. Readable but closed while
// connected. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import "Format.js" as Format

Basic.Button {
    id: selector
    required property QtObject controller
    readonly property bool panelOpen: connectionPanel.opened
    // Where the focus goes when the panel opens: "", "first" or "form".
    property string panelFocus: ""

    objectName: "connectionSelector"
    implicitHeight: Type.controlHeight
    // The height is the control token's; Basic's 6 px above and below would push the text down.
    verticalPadding: 0
    leftPadding: Type.groupSpacing
    rightPadding: Type.groupSpacing
    focusPolicy: Qt.StrongFocus
    text: controller.linkBusy ? controller.activeText : controller.selectionText
    onClicked: {
        if (connectionPanel.opened)
            connectionPanel.close()
        else if (!controller.linkBusy)
            open(selector.visualFocus ? "first" : "")
    }
    contentItem: RowLayout {
        spacing: Type.spacing
        Label {
            objectName: "selectionText"
            text: selector.text
            color: selector.controller.linkBusy ? Theme.textSecondary : Theme.textPrimary
            elide: Text.ElideRight
            textFormat: Text.PlainText
            Layout.fillWidth: true
        }
        Label { text: "▾"; color: selector.controller.linkBusy ? Theme.textDisabled : Theme.textSecondary }
    }
    background: Rectangle {
        radius: 6
        color: selector.controller.linkBusy ? Theme.surfaceDisabled : selector.down ? Theme.buttonFill : Theme.surface
        border.color: selector.visualFocus ? Theme.focusRing : selector.controller.linkBusy ? Theme.outlineVariant : Theme.outline
        border.width: 1
    }
    ToolTip.visible: hovered
    ToolTip.text: controller.linkBusy ? qsTr("%1\nDisconnect to choose another device.").arg(controller.activeText)
                : controller.selectionProblem.length > 0 ? controller.selectionProblem
                : qsTr("Choose where to connect")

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
            ? qsTr("%1. While connected, Device › %2… opens its settings.").arg(method.description).arg(method.deviceWindowTitle)
            : qsTr("%1.").arg(method.description)
    }
    function loadMethodForm() {
        const form = controller.selectedMethod ? controller.selectedMethod.settingsForm.toString() : ""
        if (form.length === 0)
            methodForm.source = ""
        else
            methodForm.setSource(form, { settings: controller.selectedSettings, method: controller.selectedMethod })
    }
    // Called once the panel is open and its form built.
    function focusPanel() {
        const target = panelFocus
        panelFocus = ""
        if (target.length === 0)
            return
        if (target === "first" && focusRow(panelRecent, row => row.enabled))
            return
        if (methodForm.status === Loader.Ready && methodForm.item.focusFirst)
            methodForm.item.focusFirst()
        else
            focusRow(panelMethods, row => row.highlighted)
    }
    function focusRow(rows, wanted) {
        for (let i = 0; i < rows.count; ++i) {
            if (wanted(rows.itemAt(i))) {
                rows.itemAt(i).forceActiveFocus(Qt.TabFocusReason)
                return true
            }
        }
        return false
    }

    // A click on a recent connection closes the panel; the second one of a
    // double click connects.
    SecondPress {
        id: secondPress
        property var recent: null
        onTaken: selector.connectTo(recent)
    }
    function connectTo(recent) {
        controller.select(recent.method, recent.settings)
        connectionPanel.close()
        controller.connectSelected()
    }
    Connections {
        target: selector.controller
        function onSelected() {
            if (connectionPanel.opened)
                selector.loadMethodForm()
        }
        function onPanelRequested(focusTarget) { selector.open(focusTarget) }
    }
    // What a form can say of the places it offers: who was there last. Told when it is loaded and when that changes: a
    // Binding with the loader's item for its target begins anew in the middle of the loading.
    readonly property var recentOfMethod: controller.recentShown.filter(entry => entry.method === controller.selectedId)
    onRecentOfMethodChanged: tellRecent()
    function tellRecent() {
        if (methodForm.status === Loader.Ready && "recent" in methodForm.item)
            methodForm.item.recent = recentOfMethod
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
        // Room for a board's name, its sign and where it was, in one row of Recent.
        width: Math.max(480, Math.min(Type.bodyPixels * 40, (Overlay.overlay ? Overlay.overlay.width : 1000) - 2 * Type.groupSpacing))
        padding: Type.groupSpacing
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onOpened: {
            selector.loadMethodForm()
            selector.focusPanel()
        }
        background: Rectangle { color: Theme.surface; border.color: Theme.outline; radius: 8 }
        contentItem: ColumnLayout {
            spacing: Type.tight
            Label {
                visible: selector.controller.recentShown.length > 0
                text: qsTr("Recent")
                color: Theme.textSecondary
                font.pointSize: Type.caption
                font.weight: Type.headingWeight
            }
            Repeater {
                id: panelRecent
                model: selector.controller.recentShown
                delegate: ListRow {
                    id: recentRow
                    required property var modelData
                    required property int index
                    objectName: "panelRecent_" + index
                    // Whose it is, where the device has said its name, and where.
                    readonly property string words: modelData.called ? Format.fill(qsTr("%1 · %2"), modelData.called, modelData.label) : modelData.label
                    text: qsTr("%1 %2").arg(selector.controller.methodById(modelData.method).title).arg(words)
                    Layout.fillWidth: true
                    contentItem: RowLayout {
                        spacing: Type.padding
                        Label {
                            text: selector.controller.methodById(recentRow.modelData.method).title
                            color: recentRow.enabled ? Theme.textMuted : Theme.textDisabled
                            elide: Text.ElideRight
                            Layout.preferredWidth: Type.bodyPixels * 4
                        }
                        Label {
                            text: recentRow.words
                            color: recentRow.enabled ? Theme.textPrimary : Theme.textDisabled
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        Label {
                            text: Format.whenText(recentRow.modelData.time)
                            color: recentRow.enabled ? Theme.textMuted : Theme.textDisabled
                            font.pointSize: Type.caption
                        }
                    }
                    function choose() {
                        selector.controller.select(modelData.method, modelData.settings)
                        connectionPanel.close()
                    }
                    Keys.onSpacePressed: event => { if (!event.isAutoRepeat) choose() }
                    onClicked: {
                        const place = mapToItem(Overlay.overlay, pressX, pressY)
                        choose()
                        secondPress.recent = modelData
                        secondPress.expect(place)
                    }
                    onActivated: selector.connectTo(modelData)
                }
            }
            Label {
                text: qsTr("New connection")
                color: Theme.textSecondary
                font.pointSize: Type.caption
                font.weight: Type.headingWeight
                Layout.topMargin: selector.controller.recentShown.length > 0 ? 8 : 0
            }
            RowLayout {
                spacing: Type.groupSpacing
                Layout.fillWidth: true
                ColumnLayout {
                    spacing: 2
                    Layout.preferredWidth: 150
                    Layout.alignment: Qt.AlignTop
                    Repeater {
                        id: panelMethods
                        model: selector.controller.methods
                        delegate: ListRow {
                            id: methodRow
                            required property var modelData
                            objectName: "panelMethod_" + modelData.id
                            text: modelData.title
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
                                color: methodRow.highlighted ? Theme.selectedForeground : Theme.textSecondary
                                font.weight: methodRow.highlighted ? Type.headingWeight : Type.bodyWeight
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
                ColumnLayout {
                    spacing: Type.padding
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Label {
                        visible: methodForm.status !== Loader.Ready
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: Theme.textSecondary
                        text: selector.controller.selectedMethod
                              ? selector.methodHint(selector.controller.selectedMethod) : ""
                    }
                    Loader {
                        id: methodForm
                        objectName: "methodForm"
                        Layout.fillWidth: true
                        onLoaded: selector.tellRecent()
                    }
                    Label {
                        objectName: "selectionProblem"
                        visible: selector.controller.selectionProblem.length > 0 && methodForm.status === Loader.Ready
                        text: selector.controller.selectionProblem
                        color: Theme.warning
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                    Loader {
                        readonly property Component below: methodForm.status === Loader.Ready && methodForm.item.below ? methodForm.item.below : null
                        visible: below !== null
                        sourceComponent: below
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
