// Reading a device's file replaces the project's copy of it. When that copy
// differs from the device's bytes as read - saved in the project and not
// written to the device - or those bytes are not known, the window asks first
// (FL-1d, the designer's words): Open the device's version beside it (the
// primary way: nothing is lost), Replace the project's copy, or Cancel, which
// has the keyboard. Edits not saved are asked about before this, as ever. MIT.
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
    // The primary way: read into a tab of its own, the copy left as it is.
    signal openDeviceVersionRequested(var file)
    // Read over the copy after all.
    signal replaceRequested(var file, string view)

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
    function ask(deviceFile, how, state) {
        file = deviceFile
        view = how
        copy = state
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
                const saved = dialog.timeText(dialog.copy.savedAt)
                if (dialog.copy.known !== true)
                    return qsTr("The device's bytes are not known for the project's copy, so it may differ from the device's file. It was saved at %1. Reading the device's file replaces it.").arg(saved)
                return dialog.copy.differs === 1
                    ? qsTr("The project's copy differs from the device's file in 1 byte. It was saved at %1 and not written to the device. Reading the device's file replaces it.").arg(saved)
                    : qsTr("The project's copy differs from the device's file in %L1 bytes. It was saved at %2 and not written to the device. Reading the device's file replaces it.").arg(dialog.copy.differs).arg(saved)
            }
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
                dialog.close()
                dialog.openDeviceVersionRequested(dialog.file)
            }
        }
        Button {
            objectName: "replaceCopyReplace"
            text: qsTr("Replace the project's copy")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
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
