// Before several of the device's files are downloaded into a folder: those that
// are there already are named and asked about, once for all of them - Replace,
// Skip those, or Cancel, which has the keyboard. One file is asked about by the
// desktop's own dialog.
//
// And one place is refused for one file and for several: where a project keeps
// its copies of the device's files, the ones the Viewer shows and changes. A
// download there took the place of a changed copy, and its open tab went on
// showing the bytes that were gone. Open is the way there, and asks first.
//
// What is there, and what is among the copies, the library knows (TelemetryFiles). MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry
import Telemetry.UX

Item {
    id: questions
    required property TelemetryFiles files
    // Saving into this local folder has begun; it was not to be, and `files.problem` says why.
    signal started(string folder)
    signal refused()
    // Another place is to be chosen for these files.
    signal placeRequested(var chosen)

    // True when these files are not to be saved there, in the folder chosen: why
    // is on the screen then.
    function amongCopies(places, chosen, folder) {
        if (!places.some(function(place) { return files.amongCopies(place) }))
            return false
        copies.chosen = chosen
        copies.folder = folder
        copies.open()
        return true
    }
    // Several files of the device, each {path, …}, into a local folder.
    function ask(chosen, folder) {
        const paths = chosen.map(function(file) { return file.path })
        const places = folder.length > 0 ? paths.map(function(path) { return files.transfers.localPathFor(folder, path) }) : []
        if (amongCopies(places, chosen, folder))
            return
        if (!files.downloadInto(paths, folder))
            refused()
        else if (files.question.what !== "files")
            started(folder)
    }
    Connections {
        target: questions.files
        function onAsked(question) {
            if (question.what !== "files")
                return
            taken.question = question
            taken.open()
        }
        // The connection has ended: nobody can have them now.
        function onQuestionChanged() {
            if (taken.visible && questions.files.question.number !== taken.question.number)
                taken.close()
        }
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).split("/").join("\\") : String(path)
    }

    Dialog {
        id: taken
        objectName: "replaceFilesDialog"
        // As the library asks it: { number, folder, total, files }.
        property var question: ({})
        readonly property var there: question.files || []
        readonly property int others: (question.total || 0) - there.length
        // The next question opens where this one stood, with its buttons under
        // the pointer: the second press of a double click is not its answer.
        property bool following: false
        Timer { id: settling; interval: Application.styleHints.mouseDoubleClickInterval }
        onAboutToShow: {
            if (following)
                settling.restart()
            following = false
        }
        function press(how) { if (!settling.running) answer(how) }
        function answer(how) {
            const folder = question.folder
            close()
            if (questions.files.answer(question.number, how) && how !== TelemetryFiles.Cancel && questions.files.question.what !== "files")
                questions.started(folder)
            following = questions.files.question.what === "files"
        }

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
                    const all = taken.question.total || 0, folder = questions.nativePath(taken.question.folder || "")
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
                    text: modelData.path.replace(/^\/+/, "")
                }
            }
            Label {
                objectName: "replaceFilesSince"
                visible: taken.question.since === true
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
                onClicked: taken.press(TelemetryFiles.Replace)
            }
            Button {
                objectName: "replaceFilesSkip"
                text: qsTr("Skip those")
                visible: taken.others > 0
                // The safe way on carries the accent, not the accepting role.
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: taken.press(TelemetryFiles.Skip)
            }
            Button {
                id: takenCancel
                objectName: "replaceFilesCancel"
                text: qsTr("Cancel")
                // Not the rejecting role, which would close it by itself.
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: taken.press(TelemetryFiles.Cancel)
            }
        }
        onOpened: takenCancel.forceActiveFocus(Qt.TabFocusReason)
        onRejected: answer(TelemetryFiles.Cancel)
    }

    Dialog {
        id: copies
        objectName: "copiesFolderDialog"
        property string folder: ""
        property var chosen: []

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
                    questions.placeRequested(copies.chosen)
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
