// Reading a device's file replaces the project's copy of it. When that copy
// differs from the device's bytes as read - saved in the project and not
// written to the device - or those bytes are not known, the window asks first
// (FL-1d, the designer's words): Open the device's version beside it (the
// primary way: nothing is lost), Replace the project's copy, or Cancel, which
// has the keyboard. Edits not saved are part of the same question: a Save asked
// for first led at once to a second one, about replacing what was just saved.
//
// The answer is about what was asked and no more. The question stands over the
// main window alone: a Viewer in a window of its own takes keys meanwhile, and
// a device may go. The host compares what is so then (same) and asks again.
//
// One question at a time (FI-1). Files asked for while it is on the screen -
// Enter on several - wait, in their order; each is asked for again once this is
// answered, and opens or has a question of its own. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "replaceCopyDialog"
    // What it asks about: the file's path on the device and how it was to be
    // opened; the project's copy, DeviceFileTransfers.copyState() of it, and
    // which edits its tab has that are not saved, by a number that grows with
    // each, 0 for none; the connection.
    property var question: ({ path: "", view: "", local: "", copy: ({}), edits: 0, connection: 0 })
    // The primary way: read into a tab of its own, the copy left as it is.
    signal openDeviceVersionRequested(var question)
    // Read over the copy after all.
    signal replaceRequested(var question)
    // One that waited, {path, view, connection}: opened, or asked about, now.
    signal openRequested(var request)

    // The files that wait.
    property var waiting: []
    property bool passing: false
    // Whether a file asked for now has to wait; it is kept then.
    function waits(request) {
        if (passing || (!visible && waiting.length === 0))
            return false
        waiting = waiting.concat([request])
        return true
    }
    function next() {
        passing = true
        while (!visible && waiting.length > 0) {
            const one = waiting[0]
            waiting = waiting.slice(1)
            openRequested(one)
        }
        passing = false
        if (visible)
            settling.restart()
    }
    // The next question opens where the last one stood, with its buttons under
    // the pointer: the second press of a double click is not its answer.
    Timer {
        id: settling
        interval: Application.styleHints.mouseDoubleClickInterval
    }
    onClosed: Qt.callLater(next)

    readonly property string fileName: question.path.substring(question.path.lastIndexOf("/") + 1)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("Replace the project's copy of %1?").arg(fileName)

    // Whether the copy differs from the device's bytes, or may.
    function differs(copy) {
        return copy.exists === true && (copy.known !== true || copy.differs > 0)
    }
    // Whether it is to be asked before a read replaces what is there.
    function needed(about) {
        return about.edits > 0 || differs(about.copy)
    }
    // Whether an answer to `asked` is one to `now` as well.
    function same(asked, now) {
        return !!asked && asked.local === now.local && asked.connection === now.connection && asked.edits === now.edits
               && ["exists", "known", "differs"].every(function(key) { return asked.copy[key] === now.copy[key] })
               && String(Number(asked.copy.savedAt)) === String(Number(now.copy.savedAt))
    }
    function ask(about) {
        question = about
        open()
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
                const copy = dialog.question.copy
                if (!dialog.differs(copy))
                    return qsTr("Your edits to it are not saved. Reading the device's file drops them.")
                const saved = dialog.timeText(copy.savedAt)
                if (copy.known !== true)
                    return qsTr("The device's bytes are not known for the project's copy, so it may differ from the device's file. It was saved at %1. Reading the device's file replaces it.").arg(saved)
                return copy.differs === 1
                    ? qsTr("The project's copy differs from the device's file in 1 byte. It was saved at %1 and not written to the device. Reading the device's file replaces it.").arg(saved)
                    : qsTr("The project's copy differs from the device's file in %L1 bytes. It was saved at %2 and not written to the device. Reading the device's file replaces it.").arg(copy.differs).arg(saved)
            }
        }
        Label {
            visible: dialog.question.edits > 0 && dialog.differs(dialog.question.copy)
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Your edits since then are not saved and go with it.")
        }
    }
    footer: DialogButtonBox {
        Button {
            objectName: "replaceCopyOpenDevice"
            text: qsTr("Open the device's version")
            // The safe way on carries the accent, not the accepting role.
            primary: true
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                dialog.openDeviceVersionRequested(dialog.question)
            }
        }
        Button {
            objectName: "replaceCopyReplace"
            text: qsTr("Replace the project's copy")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                dialog.replaceRequested(dialog.question)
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
