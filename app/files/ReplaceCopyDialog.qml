// Replace your copy of settings.csv? - asked when that is pressed in the line over the device's file, which opens beside a
// copy that was changed: Replace, or Cancel, which has the keyboard. Nothing is asked when a file is opened or read again.
//
// What is to be asked, and when, is the library's (TelemetryFiles.question): one question at a time (FI-1), for what is
// asked for meanwhile waits in its order there, and an answer holds for the copy as it stands here. This shows it. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "replaceCopyDialog"
    required property TelemetryFiles files
    // The question on the screen: { number, path, edited, changed, ... } with the copy's
    // state as DeviceFileTransfers.copyState() has it.
    property var copy: ({})
    // The next one opens where the last one stood.
    property bool following: false

    function show() {
        if (visible || files.question.what !== "copy")
            return
        copy = files.question
        if (following)
            settling.restart()
        open()
    }
    function answer(how) {
        following = true
        files.answer(copy.number, how)
        // None is asked at once: a later one has nothing to do with this press.
        if (!visible && files.question.what !== "copy")
            following = false
    }
    Connections {
        target: dialog.files
        function onAsked() {
            if (dialog.following)
                Qt.callLater(dialog.show)
            else
                dialog.show()
        }
        // Its device has gone, or the copy is in another place now: there is nothing left to answer.
        function onQuestionChanged() {
            if (dialog.visible && dialog.files.question.number !== dialog.copy.number)
                dialog.close()
        }
    }
    // The next question opens where the last one stood, with its buttons under
    // the pointer: the second press of a double click is not its answer.
    Timer {
        id: settling
        interval: Application.styleHints.mouseDoubleClickInterval
    }
    onClosed: Qt.callLater(show)
    onRejected: answer(TelemetryFiles.Cancel)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("Replace your copy of %1?").arg(copy.name || "")

    // "12:10", with the date when not today.
    function timeText(when) {
        if (!when || isNaN(when.getTime()))
            return ""
        const today = new Date()
        return when.toDateString() === today.toDateString() ? when.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
                                                            : when.toLocaleString(Qt.locale(), Locale.ShortFormat)
    }

    ColumnLayout {
        width: parent.width
        Label {
            objectName: "replaceCopyText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: {
                const copy = dialog.copy, one = copy.changed === 1
                if (copy.known !== true)
                    return qsTr("What the device had when it was read is not known, so your copy may hold changes. They would be lost.")
                const lost = one ? qsTr("The change will be lost.") : qsTr("The changes will be lost.")
                if (copy.edited === true)
                    return (one ? qsTr("1 byte of it was changed.") : qsTr("%L1 bytes of it were changed.").arg(copy.changed)) + " " + lost
                const saved = dialog.timeText(copy.savedAt)
                return (one ? qsTr("1 byte of it was changed, last at %1.").arg(saved) : qsTr("%L1 bytes of it were changed, last at %2.").arg(copy.changed).arg(saved)) + " " + lost
            }
        }
        // Of a device without an ID: the file that comes may be another one's.
        Label {
            objectName: "replaceCopyUnsure"
            visible: text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.warning
            text: dialog.copy.unsure || ""
        }
        Label {
            visible: dialog.copy.edited === true
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Your edits that are not saved go with it.")
        }
    }
    footer: DialogButtonBox {
        Button {
            objectName: "replaceCopyReplace"
            text: qsTr("Replace")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                dialog.answer(TelemetryFiles.Replace)
            }
        }
        Button {
            id: cancelButton
            objectName: "replaceCopyCancel"
            text: qsTr("Cancel")
            // Not the rejecting role, which would close it by itself.
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: if (!settling.running) dialog.reject()
        }
    }
    onOpened: cancelButton.forceActiveFocus()
}
