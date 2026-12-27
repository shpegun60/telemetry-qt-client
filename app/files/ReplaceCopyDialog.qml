// Reading a device's file replaces the project's copy of it. When that copy
// differs from the device's bytes as read - saved in the project and not
// written to the device - or those bytes are not known, the window asks first
// (FL-1d, the designer's words): Open the device's version beside it (the
// primary way: nothing is lost), Replace the project's copy, or Cancel, which
// has the keyboard. Edits not saved are part of the same question: a Save asked
// for first led at once to a second one, about replacing what was just saved.
//
// What is to be asked, and when, is the library's (TelemetryFiles.question): one
// question at a time (FI-1), for what is asked for meanwhile waits in its order
// there, and an answer holds for the copy as it stands here. This shows it. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "replaceCopyDialog"
    required property TelemetryFiles files
    // The question on the screen: { number, path, edited, ... } with the copy's
    // state as DeviceFileTransfers.copyState() has it.
    property var copy: ({})
    // Its tab has edits not saved.
    readonly property bool edited: copy.edited === true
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

    readonly property string fileName: copy.name || ""

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("Replace the project's copy of %1?").arg(fileName)

    // Whether the copy is to be asked about before a read replaces it.
    function needed(state) {
        return !!state && state.exists === true && (state.known !== true || state.differs > 0)
    }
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
                if (!dialog.needed(dialog.copy))
                    return qsTr("Your edits to it are not saved. Reading the device's file drops them.")
                const saved = dialog.timeText(dialog.copy.savedAt)
                if (dialog.copy.known !== true)
                    return qsTr("The device's bytes are not known for the project's copy, so it may differ from the device's file. It was saved at %1. Reading the device's file replaces it.").arg(saved)
                return dialog.copy.differs === 1
                    ? qsTr("The project's copy differs from the device's file in 1 byte. It was saved at %1 and not written to the device. Reading the device's file replaces it.").arg(saved)
                    : qsTr("The project's copy differs from the device's file in %L1 bytes. It was saved at %2 and not written to the device. Reading the device's file replaces it.").arg(dialog.copy.differs).arg(saved)
            }
        }
        Label {
            visible: dialog.edited && dialog.needed(dialog.copy)
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Your edits since then are not saved and go with it.")
        }
    }
    footer: DialogButtonBox {
        Button {
            objectName: "replaceCopyOpenDevice"
            // It is open beside the copy already, and its line asked for this.
            visible: dialog.copy.beside === true
            text: qsTr("Open the device's version")
            // The safe way on carries the accent, not the accepting role.
            primary: true
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                dialog.answer(TelemetryFiles.Beside)
            }
        }
        Button {
            objectName: "replaceCopyReplace"
            text: qsTr("Replace the project's copy")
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
