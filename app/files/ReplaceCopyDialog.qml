// Reading a device's file replaces the project's copy of it. When that copy
// differs from the device's bytes as read - saved in the project and not
// written to the device - or those bytes are not known, the window asks first
// (FL-1d, the designer's words): Open the device's version beside it (the
// primary way: nothing is lost), Replace the project's copy, or Cancel, which
// has the keyboard. Edits not saved are part of the same question: a Save asked
// for first led at once to a second one, about replacing what was just saved.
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
    // The device's file {path, name, …} and how it was to be opened.
    property var file: ({})
    property string view: ""
    // DeviceFileTransfers.copyState() of the project's copy.
    property var copy: ({})
    // Its tab has edits not saved.
    property bool edited: false
    // The primary way: read into a tab of its own, the copy left as it is.
    signal openDeviceVersionRequested(var file)
    // Read over the copy after all.
    signal replaceRequested(var file, string view)
    // One that waited, by its path: opened, or asked about, now.
    signal openRequested(string path, string view)

    // The files that wait, each {path, view}.
    property var waiting: []
    property bool passing: false
    // Whether a file asked for now has to wait; it is kept then.
    function waits(path, view) {
        if (passing || (!visible && waiting.length === 0))
            return false
        waiting = waiting.concat([{ path: path, view: view }])
        return true
    }
    function next() {
        passing = true
        while (!visible && waiting.length > 0) {
            const one = waiting[0]
            waiting = waiting.slice(1)
            openRequested(one.path, one.view)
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

    readonly property string fileName: file && file.path ? file.path.substring(file.path.lastIndexOf("/") + 1) : ""

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("Replace the project's copy of %1?").arg(fileName)

    // Whether the copy is to be asked about before a read replaces it.
    function needed(state) {
        return !!state && state.exists === true && (state.known !== true || state.differs > 0)
    }
    function ask(deviceFile, how, state, unsaved) {
        file = deviceFile
        view = how
        copy = state
        edited = unsaved === true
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
            text: qsTr("Open the device's version")
            // The safe way on carries the accent, not the accepting role.
            primary: true
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                dialog.openDeviceVersionRequested(dialog.file)
            }
        }
        Button {
            objectName: "replaceCopyReplace"
            text: qsTr("Replace the project's copy")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                dialog.replaceRequested(dialog.file, dialog.view)
            }
        }
        Button {
            id: cancelButton
            objectName: "replaceCopyCancel"
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
    onOpened: cancelButton.forceActiveFocus()
}
