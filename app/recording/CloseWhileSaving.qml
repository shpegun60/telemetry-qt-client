// The window was asked to close and its recording is not all in the file yet: how much is, what
// it waits for, and the ways out. It comes when saving takes longer than a moment, or at once
// when the window is asked to close again. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "closeWhileSavingDialog"
    // WatchRecording: busy, accepted, committed, held.
    required property QtObject recorder
    // The window closes at once, or stays; to wait needs no word.
    signal closeNowRequested()
    signal stayRequested()

    // The recording was told to end because the window closes.
    function begin() { delay.restart() }
    // It has ended.
    function end() {
        delay.stop()
        close()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    // A width of its own: the counts would otherwise resize the dialog.
    width: Math.min(Type.bodyPixels * 34, parent ? parent.width - 2 * Type.groupSpacing : Type.bodyPixels * 34)
    modal: true
    closePolicy: Popup.CloseOnEscape
    title: qsTr("Saving the recording")
    // It is up: nothing more of the delay, or it would come back after Cancel.
    onAboutToShow: delay.stop()
    // Waiting has the focus, so Enter loses nothing.
    onOpened: wait.forceActiveFocus(Qt.TabFocusReason)
    onRejected: stayRequested()

    Timer {
        id: delay
        interval: 1000
        onTriggered: if (dialog.recorder.busy) dialog.open()
    }
    // In a layout: a wrapped label straight in a dialog loops its implicit
    // height through the popup's content size.
    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label {
            objectName: "closeWhileSavingCount"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.textPrimary
            text: qsTr("%L1 of %L2 reads are in the file. The window closes when all of them are.")
                      .arg(Number(dialog.recorder.committed)).arg(Number(dialog.recorder.accepted))
        }
        Label {
            objectName: "closeWhileSavingHeld"
            Layout.fillWidth: true
            visible: text.length > 0
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.warning
            text: dialog.recorder.held
        }
        Label {
            objectName: "closeWhileSavingNote"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: qsTr("Closing now may lose the others.")
        }
    }
    footer: DialogButtonBox {
        Button {
            id: wait
            objectName: "closeWhileSavingWait"
            text: qsTr("Wait for it to end")
            primary: true
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            objectName: "closeWhileSavingNow"
            text: qsTr("Close now")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                dialog.close()
                dialog.closeNowRequested()
            }
        }
        Button {
            objectName: "closeWhileSavingCancel"
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
