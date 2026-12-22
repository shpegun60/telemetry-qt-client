// One panel's pending input decision; the C++ coordinator owns selection. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    required property QtObject coordinator
    required property Item sourcePanel
    required property var hostWindow
    required property string panelTitle
    readonly property bool sourceMenuVisible: !!sourcePanel && sourcePanel.contextMenuVisible
    property bool openingQueued: false
    property Item returnFocus: null
    property QtObject returnWindow: null
    property bool restoreOnClosed: false
    property string problem: ""

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : hostWindow.width) - 2 * Type.groupSpacing))
    modal: true
    focus: true
    title: qsTr("Discard input in %1?").arg(panelTitle)
    closePolicy: Popup.CloseOnEscape
    // The close/focus restoration completes before accepted activation reveals a dock.
    enter: Transition {}
    exit: Transition {}

    function clearUnusedOrigin() {
        if (!visible && !openingQueued && !sourceMenuVisible &&
            !(coordinator && coordinator.pending)) {
            returnFocus = null
            returnWindow = null
        }
    }
    function scheduleOpen() {
        // Capture before native Popup.Window activation, not after it closes.
        // The request and Menu.closed are direct receivers whose order is not
        // part of the host contract, so keep this through their deferred turn.
        if (sourceMenuVisible && !visible && !openingQueued) {
            returnWindow = sourcePanel.Window.window
            returnFocus = sourcePanel.contextMenuReturnFocus
        }
        if (!coordinator || !coordinator.pending || !sourcePanel) {
            if (visible) {
                restoreOnClosed = activeFocus
                close()
            }
            Qt.callLater(clearUnusedOrigin)
            return
        }
        if (visible || openingQueued || sourceMenuVisible)
            return
        openingQueued = true
        Qt.callLater(openPending)
    }
    function openPending() {
        openingQueued = false
        if (!coordinator || !coordinator.pending || !sourcePanel || sourceMenuVisible || visible)
            return
        problem = ""
        if (!returnWindow || !returnWindow.visible || !returnFocus ||
            !returnFocus.visible || returnFocus.Window.window !== returnWindow) {
            // Ordinary tree/keyboard activation has no preceding context menu.
            returnWindow = sourcePanel.Window.window
            returnFocus = sourcePanel.Window.activeFocusItem
        }
        hostWindow.requestActivate()
        open()
    }
    function discardAndSelect() {
        if (!coordinator || !coordinator.pending)
            return
        if (!coordinator.confirm() && coordinator.pending)
            problem = qsTr("Finish the current operation and try again.")
    }
    onSourceMenuVisibleChanged: scheduleOpen()
    Component.onCompleted: scheduleOpen()
    Connections {
        target: dialog.coordinator
        function onStateChanged() { dialog.scheduleOpen() }
    }
    onOpened: cancelButton.forceActiveFocus(Qt.TabFocusReason)
    onRejected: if (coordinator && coordinator.pending) coordinator.cancel()
    onClosed: {
        const item = returnFocus
        const origin = returnWindow
        const restore = restoreOnClosed
        returnFocus = null
        returnWindow = null
        restoreOnClosed = false
        if (restore && origin && origin.visible) {
            origin.requestActivate()
            if (item && item.visible && item.Window.window === origin)
                item.forceActiveFocus(Qt.OtherFocusReason)
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label {
            Layout.fillWidth: true
            text: qsTr("Your current input will be lost. Discard it and select:")
            color: Theme.textSecondary
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "endpointDiscardTarget"
            Layout.fillWidth: true
            text: dialog.coordinator ? dialog.coordinator.targetLabel : ""
            textFormat: Text.PlainText
            font.weight: Type.headingWeight
            color: Theme.textPrimary
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Label {
            objectName: "endpointDiscardProblem"
            Layout.fillWidth: true
            visible: text.length > 0
            text: dialog.problem
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.warning
            Accessible.role: Accessible.AlertMessage
        }
    }
    footer: Item {
        implicitWidth: buttons.implicitWidth + 2 * Type.padding
        implicitHeight: Type.controlHeight + 2 * Type.padding
        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Type.padding
            spacing: Type.spacing
            Button {
                objectName: "endpointDiscardConfirm"
                text: qsTr("Discard and select")
                palette.buttonText: Theme.warning
                enabled: !!dialog.coordinator && dialog.coordinator.pending
                onClicked: dialog.discardAndSelect()
                Keys.onReturnPressed: dialog.discardAndSelect()
                Keys.onEnterPressed: dialog.discardAndSelect()
                Keys.onShortcutOverride: function(event) { event.accepted = true }
            }
            Button {
                id: cancelButton
                objectName: "endpointDiscardCancel"
                text: qsTr("Cancel")
                highlighted: true
                onClicked: dialog.reject()
                Keys.onReturnPressed: dialog.reject()
                Keys.onEnterPressed: dialog.reject()
                Keys.onShortcutOverride: function(event) { event.accepted = true }
            }
        }
    }
}
