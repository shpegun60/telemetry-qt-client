// The window was asked to close while a value written to the device, a Command, a Service or a
// Batch with any of them is under way:
// what waits for an answer, that the device may have done it already, and the ways out. Waiting is
// what happens without a word, as for a recording still being saved, so it comes only when the
// answer takes longer than a moment, or at once when the window is asked to close again. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "closeDuringCallDialog"
    // {what: its name, kind: "write", "command", "service" or "batch", path}; null when nothing is.
    property var call: null
    readonly property string kind: call ? call.kind : ""
    readonly property bool ofWrite: kind === "write"
    readonly property bool ofService: kind === "service"
    readonly property bool ofBatch: kind === "batch"
    // The window closes at once, or stays; to wait needs no word.
    signal closeNowRequested()
    signal stayRequested()

    // The window waits for this answer, to close then.
    function begin(underWay) {
        call = underWay
        delay.restart()
    }
    // It has come, or the wait is over.
    function end() {
        delay.stop()
        close()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(Type.bodyPixels * 34, parent ? parent.width - 2 * Type.groupSpacing : Type.bodyPixels * 34)
    modal: true
    closePolicy: Popup.CloseOnEscape
    title: ofService ? qsTr("Waiting for a Service") : ofBatch ? qsTr("Waiting for the Batch")
         : ofWrite ? qsTr("Waiting for a write") : qsTr("Waiting for a Command")
    // It is up: nothing more of the delay, or it would come back after Cancel.
    onAboutToShow: delay.stop()
    // Waiting has the focus, so Enter loses nothing.
    onOpened: wait.forceActiveFocus(Qt.TabFocusReason)
    onRejected: stayRequested()

    Timer {
        id: delay
        interval: 400
        onTriggered: dialog.open()
    }
    // In a layout: a wrapped label straight in a dialog loops its implicit
    // height through the popup's content size.
    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label {
            objectName: "closeDuringCallText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.textPrimary
            text: dialog.ofBatch
                  ? qsTr("The Batch is not done yet. The window closes when it is.")
                  : dialog.ofWrite
                  ? qsTr("The device has not answered the write to %1 yet. The window closes when it does.").arg(dialog.call.path)
                  : qsTr("The device has not answered %1 yet. The window closes when it does.").arg(dialog.call ? dialog.call.path : "")
        }
        Label {
            objectName: "closeDuringCallNote"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.textSecondary
            text: dialog.ofBatch
                  ? qsTr("The device may have done some of its items already. Closing now takes nothing back, loses the answers and sends no more items.")
                  : dialog.ofWrite
                  ? qsTr("The device may have taken the value already, or not. Closing now does not take it back and loses the answer.")
                  : dialog.ofService
                  ? qsTr("The device may have run it already. Closing now does not take it back and loses the answer.")
                  : qsTr("The device may have executed it already. Closing now does not take it back and loses the answer.")
        }
    }
    footer: DialogButtonBox {
        Button {
            id: wait
            objectName: "closeDuringCallWait"
            text: qsTr("Wait for it to end")
            primary: true
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            objectName: "closeDuringCallNow"
            text: qsTr("Close now")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                dialog.close()
                dialog.closeNowRequested()
            }
        }
        Button {
            objectName: "closeDuringCallCancel"
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
