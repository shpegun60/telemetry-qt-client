// Write to the device: why a copy cannot be written now, the question before
// it is, its run as a row of the transfers, and what its end needs - the
// conflict when the device's file changed after it was read, the warning
// when a write stopped part way, the reason when nothing was written. MIT.
//
// The copy written is the one on disk: edits not saved are saved here first,
// and a failed save stops it. The device's file is checked again inside the
// run (DeviceFileTransfers.upload), so a change between the question and the
// write still stops it.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Item {
    id: writer
    required property QtObject transfers
    required property QtObject files
    required property QtObject session
    required property QtObject provider
    required property QtObject viewerFiles
    property string deviceName: ""
    // The connected device's folder; asked for when a write starts.
    property var deviceFolder: function() { return "" }
    // "Open the device's version": the host reads it into a tab of its own.
    signal deviceVersionRequested(string devicePath)
    // A write started: the host brings its row and progress into sight.
    signal writeStarted()
    // The viewer showing a copy, while its tab is open; null otherwise.
    property var viewerFor: function(localFile) { return null }

    // DeviceFileTransfers.Outcome, as numbers.
    readonly property int outcomeChanged: 4
    readonly property int outcomeNotKnown: 5
    readonly property int outcomePartial: 8
    readonly property int stateCancelled: 3
    readonly property int stateWritten: 6

    // The writes this started, by the copy they write - rows move when
    // finished ones are cleared - with the device's path each writes to.
    property var running: ({})
    function remember(localFile, devicePath) {
        const next = running
        next[localFile] = devicePath
        running = next
    }
    function forget(localFile) {
        const next = running
        delete next[localFile]
        running = next
    }
    // The latest upload row that writes localFile, now.
    function uploadRowOf(localFile) {
        for (let row = transfers.rowCount() - 1; row >= 0; --row)
            if (transfers.localFileAt(row) === localFile && transfers.outcomeAt(row) !== 0)
                return row
        return -1
    }
    // Writes it again anyway, from its row as it is now.
    function writeAgain(localFile, devicePath) {
        const row = uploadRowOf(localFile)
        remember(localFile, devicePath)
        if (row < 0 || !transfers.retry(row, true))
            forget(localFile)
        else
            writeStarted()
    }

    function nameOf(path) {
        return path.substring(path.lastIndexOf("/") + 1)
    }
    // The device's listing of the viewer's file; empty when it lists none.
    function listing(viewer) {
        if (!viewer || !viewer.content || viewer.content.devicePath.length === 0)
            return ({})
        return files.fileAt(files.indexOfPath(viewer.content.devicePath))
    }
    // Why the viewer's copy cannot be written to the device now; empty when it can.
    function blocked(viewer) {
        if (!viewer || !viewer.content || viewer.content.devicePath.length === 0)
            return ""
        const content = viewer.content
        // The connection's own files are never written from here, whatever
        // their Stat says; the identity changes through the rename.
        if (session.protocolFile(content.devicePath))
            return content.devicePath === "/telemetry/identity.bin" && session.renamable
                ? qsTr("%1 holds the device's name: use Device › Rename the device…").arg(content.devicePath)
                : qsTr("%1 is one of the connection's own files and is not written from here").arg(content.devicePath)
        if (!session.ready && !session.filesOnly)
            return qsTr("Connect to write")
        // A copy opened from another device's folder is not this device's.
        if (!viewer.deviceConnected)
            return qsTr("This copy is another device's: connect to it to write")
        if (files.loading)
            return qsTr("Reading the device's list of files…")
        if (!content.loaded)
            return qsTr("The copy is not read yet")
        if (!provider.details.allowMutations)
            return qsTr("Read-only: press Read-only in the header to allow changes")
        const file = listing(viewer)
        if (file.path === undefined)
            return qsTr("The device does not list %1").arg(content.devicePath)
        if (!file.writable)
            return qsTr("The device does not allow writing %1").arg(content.devicePath)
        if (file.sizeKnown && file.size !== content.size)
            return qsTr("This copy is %1 and the device's file %2; the device cannot change a file's size")
                .arg(files.formatSize(content.size)).arg(files.formatSize(file.size))
        if (content.hasReference && content.referenceDiffers === 0 && !content.modified)
            return qsTr("Same as the device's bytes")
        return ""
    }
    function ask(viewer) {
        if (blocked(viewer).length > 0)
            return
        question.viewer = viewer
        question.problem = ""
        question.open()
    }
    // Saved first, editing and Live stopped; then the run, checked again on
    // the device. Without a record here it can only be written anyway.
    function start(viewer) {
        const content = viewer.content
        if (content.modified) {
            const problem = viewer.save()
            if (problem && problem.length > 0) {
                question.viewer = viewer
                question.problem = qsTr("Not written: the copy could not be saved: %1").arg(problem)
                Qt.callLater(question.open)
                return
            }
        }
        if (content.editing)
            viewer.stopEditing()
        if (content.live)
            content.live.running = false
        const file = listing(viewer)
        // Kept before the run: its end may come at once.
        remember(content.localFile, content.devicePath)
        const row = transfers.upload(content.devicePath, file.fileIndex, content.localFile, deviceFolder(),
                                     !content.hasReference, viewerFiles)
        if (row >= 0) {
            // Never a step (UR-1): the first Ctrl+Z in the file says so.
            content.history.noteIrreversible(
                qsTr("Writing %1 to the device is not undone; Undo changes only the copy on this computer.")
                    .arg(nameOf(content.devicePath)))
            writeStarted()
            return
        }
        forget(content.localFile)
        notWritten.devicePath = content.devicePath
        notWritten.message = (!session.ready && !session.filesOnly
                              ? qsTr("The connection ended before it started. The device's %1 is unchanged.")
                              : qsTr("It is not a copy in the connected device's folder. The device's %1 is unchanged."))
            .arg(nameOf(content.devicePath))
        notWritten.open()
    }
    Connections {
        target: writer.transfers
        function onFinished(row, state, result) {
            const localFile = writer.transfers.localFileAt(row)
            const outcome = writer.transfers.outcomeAt(row)
            const path = writer.running[localFile]
            if (path === undefined || outcome === 0)
                return
            writer.forget(localFile)
            if (outcome === writer.outcomeChanged || outcome === writer.outcomeNotKnown) {
                conflict.localFile = localFile
                conflict.devicePath = path
                conflict.known = outcome === writer.outcomeChanged
                conflict.open()
            } else if (outcome === writer.outcomePartial) {
                partial.localFile = localFile
                partial.devicePath = path
                partial.message = result
                partial.open()
            } else if (state !== writer.stateWritten && state !== writer.stateCancelled) {
                const prefix = qsTr("Not written: ")
                const reason = result.startsWith(prefix) ? result.substring(prefix.length) : result
                notWritten.devicePath = path
                notWritten.message = qsTr("%1. The device's %2 is unchanged.")
                    .arg(reason.charAt(0).toUpperCase() + reason.substring(1)).arg(writer.nameOf(path))
                notWritten.open()
            }
        }
    }

    Dialog {
        id: question
        objectName: "writeToDeviceQuestion"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(300, Math.min(500, (parent ? parent.width : 500) - 32))
        modal: true
        property var viewer: null
        property string problem: ""
        readonly property var content: viewer ? viewer.content : null
        readonly property bool known: !!content && content.hasReference
        readonly property string name: content ? writer.nameOf(content.devicePath) : ""
        title: writer.deviceName.length > 0 ? qsTr("Write %1 to %2?").arg(name).arg(writer.deviceName)
                                            : qsTr("Write %1 to the device?").arg(name)
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            width: parent.width
            spacing: Type.padding
            Label {
                objectName: "writeToDeviceDifference"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: !question.content ? ""
                    : !question.known
                      ? qsTr("The device's bytes are not known in the project, so the difference cannot be counted. The whole file, %1, is sent to the device's %2.")
                            .arg(writer.files.formatSize(question.content.size)).arg(question.content.devicePath)
                    : question.content.referenceDiffers === 1
                      ? qsTr("1 byte differs from %1. The whole file, %2, is sent to the device's %3.")
                            .arg(question.content.referenceLabel).arg(writer.files.formatSize(question.content.size))
                            .arg(question.content.devicePath)
                      : qsTr("%L1 bytes differ from %2. The whole file, %3, is sent to the device's %4.")
                            .arg(question.content.referenceDiffers).arg(question.content.referenceLabel)
                            .arg(writer.files.formatSize(question.content.size)).arg(question.content.devicePath)
            }
            Label {
                visible: !!question.content && question.content.modified
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Unsaved edits are saved in the project first.")
            }
            Label {
                objectName: "writeToDeviceProblem"
                visible: question.problem.length > 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.error
                text: question.problem
                Accessible.role: Accessible.AlertMessage
            }
        }
        onOpened: {
            standardButton(Dialog.Ok).text = known ? qsTr("Write to the device") : qsTr("Write anyway")
            standardButton(Dialog.Cancel).forceActiveFocus(Qt.TabFocusReason)
        }
        onAccepted: writer.start(viewer)
    }

    Dialog {
        id: conflict
        objectName: "writeToDeviceConflict"
        parent: Overlay.overlay
        anchors.centerIn: parent
        // Three buttons, the longest "Open the device's version", side by side.
        width: Math.max(300, Math.min(640, (parent ? parent.width : 640) - 32))
        modal: true
        property string localFile: ""
        property string devicePath: ""
        // Changed since it was read (true), or never read here (false).
        property bool known: true
        property string label: ""
        title: known ? qsTr("The device's %1 has changed").arg(writer.nameOf(devicePath))
                     : qsTr("The device's %1 is not known in the project").arg(writer.nameOf(devicePath))
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: conflict.label.length > 0
                      ? qsTr("%1 is different now from %2. Writing replaces the device's version with this copy.")
                            .arg(conflict.devicePath).arg(conflict.label)
                      : qsTr("Nothing in the project records what %1 was, so it cannot be compared. Writing replaces the device's version with this copy.")
                            .arg(conflict.devicePath)
            }
        }
        footer: DialogButtonBox {
            // The safe way on is the primary one; writing over the device's
            // change is a plain button, and Cancel has the keyboard.
            Button {
                objectName: "writeToDeviceOpenVersion"
                text: qsTr("Open the device's version")
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    conflict.close()
                    writer.deviceVersionRequested(conflict.devicePath)
                }
            }
            Button {
                objectName: "writeToDeviceAnyway"
                text: qsTr("Write anyway")
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: conflict.accept()
            }
            Button {
                id: conflictCancel
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onAboutToShow: {
            const viewer = writer.viewerFor(localFile)
            label = known && viewer && viewer.content && viewer.content.hasReference ? viewer.content.referenceLabel : ""
        }
        onOpened: conflictCancel.forceActiveFocus(Qt.TabFocusReason)
        onAccepted: writer.writeAgain(localFile, devicePath)
    }

    Dialog {
        id: partial
        objectName: "writeToDevicePartial"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(300, Math.min(500, (parent ? parent.width : 500) - 32))
        modal: true
        property string localFile: ""
        property string devicePath: ""
        property string message: ""
        title: qsTr("Writing %1 stopped part way").arg(writer.nameOf(devicePath))
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.error
                text: partial.message
                Accessible.role: Accessible.AlertMessage
            }
        }
        footer: DialogButtonBox {
            Button {
                objectName: "writeToDeviceAgain"
                text: qsTr("Write again")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            Button {
                id: partialClose
                text: qsTr("Close")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onOpened: partialClose.forceActiveFocus(Qt.TabFocusReason)
        onAccepted: writer.writeAgain(localFile, devicePath)
    }

    Dialog {
        id: notWritten
        objectName: "writeToDeviceNotWritten"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(300, Math.min(500, (parent ? parent.width : 500) - 32))
        modal: true
        property string message: ""
        property string devicePath: ""
        title: qsTr("%1 was not written").arg(writer.nameOf(devicePath))
        standardButtons: Dialog.Close
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: notWritten.message
            }
        }
    }
}
