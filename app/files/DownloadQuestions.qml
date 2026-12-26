// Before several of the device's files are downloaded into a folder: those that
// are there already are named and asked about, once for all of them - Replace,
// Skip those, or Cancel, which has the keyboard. One file is asked about by the
// desktop's own dialog.
//
// And one place is refused for one file and for several: where a project keeps
// its copies of the device's files, the ones the Viewer shows and changes. A
// download there took the place of a changed copy, and its open tab went on
// showing the bytes that were gone. Open is the way there, and asks first. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Item {
    id: questions
    // DeviceFileTransfers.
    required property QtObject transfers
    // ProjectState.
    required property QtObject project
    // Every question is answered: these files, into this local folder.
    signal downloadRequested(var files, string folder)
    // Another place is to be chosen for these files.
    signal placeRequested(var files)

    // Whether this file would lie among a project's copies: this project's, or
    // any other's, by the record kept of each.
    function amongCopies(localFile) {
        return project.relativePath(localFile).toLowerCase().startsWith("devices/")
               || transfers.devicePathOf(localFile).length > 0
    }
    // True when these files are not to be saved there, in the folder chosen: why
    // is on the screen then.
    function refused(localFiles, files, folder) {
        if (!localFiles.some(amongCopies))
            return false
        copies.files = files
        copies.folder = folder
        copies.open()
        return true
    }
    // Several files of the device, each {path, …}, into a local folder.
    function ask(files, folder) {
        // No folder of this computer: nothing can be there, and the host says so.
        if (folder.length === 0) {
            downloadRequested(files, folder)
            return
        }
        const places = files.map(function(file) { return transfers.localPathFor(folder, file.path) })
        if (refused(places, files, folder))
            return
        taken.folder = folder
        taken.files = files
        taken.there = files.filter(function(file, i) { return transfers.copyState(places[i], file.path).exists === true })
        if (taken.there.length > 0)
            taken.open()
        else
            downloadRequested(files, folder)
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).split("/").join("\\") : String(path)
    }

    Dialog {
        id: taken
        objectName: "replaceFilesDialog"
        property string folder: ""
        property var files: []
        property var there: []
        readonly property int others: files.length - there.length

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
        modal: true
        title: there.length === 1 ? qsTr("Replace the file that is there?") : qsTr("Replace the %1 files that are there?").arg(there.length)
        ColumnLayout {
            width: parent.width
            spacing: Type.spacing
            Label {
                objectName: "replaceFilesText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    const all = taken.files.length, folder = questions.nativePath(taken.folder)
                    if (taken.others === 0)
                        return qsTr("All %1 files are in %2 already.").arg(all).arg(folder)
                    return taken.there.length === 1 ? qsTr("1 of the %1 files is in %2 already.").arg(all).arg(folder)
                                                    : qsTr("%1 of the %2 files are in %3 already.").arg(taken.there.length).arg(all).arg(folder)
                }
            }
            // By their paths in the folder, which are the device's own.
            ListView {
                objectName: "replaceFilesList"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 8 * Type.rowHeight)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: taken.there
                ScrollBar.vertical: ScrollBar {}
                delegate: Label {
                    required property var modelData
                    width: ListView.view.width
                    height: Type.rowHeight
                    leftPadding: Type.padding
                    rightPadding: Type.groupSpacing
                    verticalAlignment: Text.AlignVCenter
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    text: modelData.path.replace(/^\/+/, "")
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                text: qsTr("Replacing them loses what is in them now.")
            }
        }
        footer: DialogButtonBox {
            Button {
                objectName: "replaceFilesReplace"
                text: qsTr("Replace")
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    taken.close()
                    questions.downloadRequested(taken.files, taken.folder)
                }
            }
            Button {
                objectName: "replaceFilesSkip"
                text: qsTr("Skip those")
                visible: taken.others > 0
                // The safe way on carries the accent, not the accepting role.
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    taken.close()
                    questions.downloadRequested(taken.files.filter(function(file) { return !taken.there.includes(file) }), taken.folder)
                }
            }
            Button {
                id: takenCancel
                objectName: "replaceFilesCancel"
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onOpened: takenCancel.forceActiveFocus(Qt.TabFocusReason)
    }

    Dialog {
        id: copies
        objectName: "copiesFolderDialog"
        property string folder: ""
        property var files: []

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
        modal: true
        title: qsTr("Choose another folder")
        ColumnLayout {
            width: parent.width
            spacing: Type.spacing
            Label {
                objectName: "copiesFolderText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("%1 holds the project's own copies of the device's files, with what you changed in them. A download there would take their place.")
                          .arg(questions.nativePath(copies.folder))
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                text: qsTr("To read the device's file into the project's copy, open it: a changed copy is asked about first.")
            }
        }
        footer: DialogButtonBox {
            Button {
                id: another
                objectName: "copiesFolderChoose"
                text: qsTr("Choose another folder…")
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    copies.close()
                    questions.placeRequested(copies.files)
                }
            }
            Button {
                objectName: "copiesFolderCancel"
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onOpened: another.forceActiveFocus(Qt.TabFocusReason)
    }
}
