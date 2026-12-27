// Before files of the device are downloaded: of several into a folder, those
// that are there already are named and asked about, once for all of them -
// Replace, Skip those, or Cancel, which has the keyboard. One file is asked
// about by the desktop's own dialog.
//
// And one place is refused for one file and for several: where a project keeps
// its copies of the device's files, the ones the Viewer shows and changes. A
// download there took the place of a changed copy, and its open tab went on
// showing the bytes that were gone. Open is the way there, and asks first.
//
// One question at a time: a second download, asked for in a window that is not
// under the question, waits for its turn.
//
// A request goes by one place alone, look(), right before its files are
// downloaded: at each place there is nothing, or what the person agreed to
// lose, as it was then. Whatever came there or was saved since is asked about,
// and only that. MIT.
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
    // FileStamp.
    required property QtObject stamps
    // A request is {files, folder, local, connection}: files of the device, each
    // {path, …}; the local folder; for one file whose place was chosen by name,
    // that place; the connection they were listed on. And here: agreed, by a
    // file's path, the stamp of what may be lost for it, "" for nothing; chosen,
    // whether the person has been asked about it before.
    // Every question is answered: these are to be downloaded.
    signal downloadRequested(var request)
    // Another place is to be chosen for these files.
    signal placeRequested(var files)

    property var waiting: []
    readonly property bool asking: taken.visible || copies.visible
    function ask(request) {
        const chosen = request.local !== undefined, agreed = {}
        // About one file the desktop's dialog has asked, as it is now; about
        // several nobody has.
        for (const file of request.files)
            agreed[file.path] = chosen ? stamps.of(request.local) : ""
        waiting = waiting.concat([Object.assign({ agreed: agreed, chosen: chosen }, request)])
        next()
    }
    function next() {
        while (!asking && waiting.length > 0) {
            const one = waiting[0]
            waiting = waiting.slice(1)
            look(one)
        }
    }
    // The next question opens where the last one stood, with its buttons under
    // the pointer: the second press of a double click is not its answer.
    function answered() {
        Qt.callLater(function() {
            questions.next()
            if (questions.asking)
                settling.restart()
        })
    }
    Timer {
        id: settling
        interval: Application.styleHints.mouseDoubleClickInterval
    }

    // Whether this file would lie among a project's copies: this project's, or
    // any other's, by the record kept of each.
    function amongCopies(localFile) {
        return project.relativePath(localFile).toLowerCase().startsWith("devices/")
               || transfers.devicePathOf(localFile).length > 0
    }
    function placeOf(request, file) {
        return request.local !== undefined ? request.local
             : request.folder.length > 0 ? transfers.localPathFor(request.folder, file.path) : ""
    }
    // Asks what is to be asked of a request, or lets it go.
    function look(request) {
        // Without a folder of this computer nothing can be there, and the host says so.
        if (request.files.some(function(file) { return questions.amongCopies(placeOf(request, file)) })) {
            copies.request = request
            copies.open()
            return
        }
        const there = [], found = {}
        for (const file of request.files) {
            const stamp = stamps.of(placeOf(request, file))
            if (stamp.length === 0 || stamp === request.agreed[file.path])
                continue
            there.push(file)
            found[file.path] = stamp
        }
        if (there.length === 0) {
            downloadRequested(request)
            return
        }
        taken.request = request
        taken.there = there
        taken.found = found
        taken.open()
    }
    function among(files, file) { return files.some(function(each) { return each.path === file.path }) }
    // Replace: those named may be lost, as they were when they were named.
    // Skip those: the others alone. Then it is looked at again, before all else.
    function answer(replace) {
        const request = taken.request
        const next = replace ? { chosen: true, agreed: Object.assign({}, request.agreed, taken.found) }
                             : { chosen: true, files: request.files.filter(function(file) { return !questions.among(taken.there, file) }) }
        waiting = [Object.assign({}, request, next)].concat(waiting)
        taken.close()
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).split("/").join("\\") : String(path)
    }

    Dialog {
        id: taken
        objectName: "replaceFilesDialog"
        property var request: ({ files: [], folder: "" })
        property var there: []
        property var found: ({})
        readonly property int others: request.files.length - there.length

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
                    const all = taken.request.files.length, folder = questions.nativePath(taken.request.folder)
                    if (all === 1)
                        return qsTr("It is in %1 already.").arg(folder)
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
                    // One file has the name that was chosen for it.
                    text: taken.request.local !== undefined ? taken.request.local.substring(taken.request.local.lastIndexOf("/") + 1)
                                                            : modelData.path.replace(/^\/+/, "")
                }
            }
            Label {
                objectName: "replaceFilesSince"
                visible: taken.request.chosen === true
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: taken.there.length === 1 ? qsTr("It came there, or was saved, after you chose.")
                                               : qsTr("They came there, or were saved, after you chose.")
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                text: taken.there.length === 1 ? qsTr("Replacing it loses what is in it now.") : qsTr("Replacing them loses what is in them now.")
            }
        }
        footer: DialogButtonBox {
            Button {
                objectName: "replaceFilesReplace"
                text: qsTr("Replace")
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: if (!settling.running) questions.answer(true)
            }
            Button {
                objectName: "replaceFilesSkip"
                text: qsTr("Skip those")
                visible: taken.others > 0
                // The safe way on carries the accent, not the accepting role.
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: if (!settling.running) questions.answer(false)
            }
            Button {
                id: takenCancel
                objectName: "replaceFilesCancel"
                text: qsTr("Cancel")
                // Not the rejecting role, which would close it by itself.
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: if (!settling.running) taken.reject()
            }
        }
        onOpened: takenCancel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: questions.answered()
    }

    Dialog {
        id: copies
        objectName: "copiesFolderDialog"
        property var request: ({ files: [], folder: "" })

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
                          .arg(questions.nativePath(copies.request.folder))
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
                    if (settling.running) return
                    copies.close()
                    questions.placeRequested(copies.request.files)
                }
            }
            Button {
                objectName: "copiesFolderCancel"
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: if (!settling.running) copies.reject()
            }
        }
        onOpened: another.forceActiveFocus(Qt.TabFocusReason)
        onClosed: questions.answered()
    }
}
