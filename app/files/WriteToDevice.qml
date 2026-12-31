// Write to the device: why a copy cannot be written now, the question before
// it is, its run as a row of the transfers, and what its end needs - the
// conflict when the device's file changed after it was read, the warning
// when a write stopped part way, the reason when nothing was written. Ends
// that come together ask one at a time, each about its own file. MIT.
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
    // Where it is connected, "Serial COM6": that is said of a device without a name, and is no name of one.
    property string place: ""
    // The open project's folder, empty without one: an end is answered only
    // while the project its copy belongs to is open.
    property string projectFolder: ""
    // The connected device's folder; asked for when a write starts.
    property var deviceFolder: function() { return "" }
    // "Open the device's version": the host reads it into a tab of its own.
    signal deviceVersionRequested(string devicePath)
    // A write started: the host brings its row and progress into sight.
    signal writeStarted()
    // Where two of one file are open: "device" for the device's own beside a copy, "yours" for the copy; "" else.
    property var whoseIs: function(localFile) { return "" }
    // Of a copy, where the device does not say which one it is: the sentence that says so, for its name is an address then; "" else.
    property var unsureOf: function(localFile) { return "" }
    // The viewer showing a copy, while its tab is open; null otherwise.
    property var viewerFor: function(localFile) { return null }

    // DeviceFileTransfers.Outcome, as numbers.
    readonly property int outcomeChanged: 4
    readonly property int outcomeNotKnown: 5
    readonly property int outcomePartial: 8
    readonly property int stateCancelled: 3
    readonly property int stateWritten: 6

    // Which connection this is, counted: a write belongs to the one it was
    // started on, and is never repeated on another, even to the same device.
    readonly property bool connected: session.ready || session.filesOnly
    property int connectionNumber: 0
    onConnectedChanged: if (connected) ++connectionNumber

    // The writes this started, by the copy they write - rows move when
    // finished ones are cleared - each with the device's path it writes to,
    // its connection and its project.
    property var running: ({})
    function remember(localFile, devicePath) {
        const next = running
        next[localFile] = { localFile: localFile, devicePath: devicePath, connection: connectionNumber, project: projectFolder,
                            unsaid: session.deviceId.length === 0 }
        running = next
    }
    function forget(localFile) {
        const next = running
        delete next[localFile]
        running = next
    }
    // Writes it again anyway, from its own row wherever that is now.
    function writeAgain(end) {
        const row = transfers.rowOfId(end.id)
        remember(end.localFile, end.devicePath)
        if (whyNotAgain(end).length === 0 && row >= 0 && transfers.retry(row, true)) {
            writeStarted()
            return
        }
        forget(end.localFile)
        askAbout({ devicePath: end.devicePath, outcome: 0,
                   message: qsTr("It could not be started again. Write it to the device from its tab.") })
    }

    // The ends that wait for their dialog, the oldest first. Each keeps its
    // own file, path and row; its words are made when it is shown.
    property var ends: []
    readonly property bool asking: question.visible || conflict.visible || partial.visible || notWritten.visible
    function askAbout(end) {
        ends = ends.concat([end])
        showNext()
    }
    function showNext() {
        while (!asking && ends.length > 0) {
            const end = ends[0]
            ends = ends.slice(1)
            // Tried again from its row in Transfers while it waited: that is
            // the answer, and what the question would say is no longer so.
            const row = end.id !== undefined ? transfers.rowOfId(end.id) : -1
            if (row >= 0 && transfers.outcomeAt(row) !== end.outcome)
                continue
            if (end.outcome === outcomeChanged || end.outcome === outcomeNotKnown)
                conflict.show(end)
            else if (end.outcome === outcomePartial)
                partial.show(end)
            else
                notWritten.show(end)
        }
    }
    // Why an end can no longer be acted on, empty while it can: nothing goes
    // to another connection's device, or from a project that is not open.
    function whyOver(end) {
        if (end.project !== projectFolder)
            return qsTr("Its project is no longer open, so nothing more is written from here.")
        if (!connected || end.connection !== connectionNumber)
            return qsTr("The connection it was started on has ended, so nothing more is written from here. Once connected, write it to the device again from its tab.")
        return ""
    }

    // Why an end cannot be written again: it is over, or changes were locked
    // while the write ran or its question waited. Reading stays possible.
    function whyNotAgain(end) {
        const over = whyOver(end)
        return over.length > 0 || provider.details.allowMutations ? over
            : qsTr("Changes to the device are locked now, so nothing is written from here. Press Read-only in the header to allow them, then write it to the device again from its tab.")
    }

    // Why the question before a write, asked then, cannot be answered with yes now.
    function whyNotNow(viewer, asked) {
        const over = asked ? whyNotAgain(asked) : "", why = over.length > 0 ? "" : blocked(viewer)
        return why.length > 0 ? qsTr("%1.").arg(why) : over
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
        // Which one would be written nobody could tell: it is the copy that is a person's.
        if (whoseIs(content.localFile) === "device")
            return qsTr("This is the device's file: open your copy to write it")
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
        question.asked = { connection: connectionNumber, project: projectFolder }
        question.open()
    }
    // Saved first, editing and Live stopped; then the run, checked again on
    // the device. Without a record here it can only be written anyway. What the
    // question was asked of may be gone by now, or locked: `asked` says when it was.
    function start(viewer, asked) {
        const content = viewer.content
        const why = whyNotNow(viewer, asked)
        if (why.length > 0) {
            askAbout({ devicePath: content.devicePath, outcome: 0, message: why })
            return
        }
        if (content.modified) {
            // Not by the viewer, which would ask over this question what becomes of another program's bytes.
            const problem = content.save()
            if (problem && problem.length > 0) {
                question.viewer = viewer
                question.asked = asked || { connection: connectionNumber, project: projectFolder }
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
        askAbout({ devicePath: content.devicePath, outcome: 0,
                   message: (!connected
                             ? qsTr("The connection ended before it started. The device's %1 is unchanged.")
                             : qsTr("It is not a copy in the connected device's folder. The device's %1 is unchanged."))
                       .arg(nameOf(content.devicePath)) })
    }
    Connections {
        target: writer.transfers
        function onFinished(row, state, result) {
            const localFile = writer.transfers.localFileAt(row)
            const outcome = writer.transfers.outcomeAt(row)
            const write = writer.running[localFile]
            if (write === undefined || outcome === 0)
                return
            writer.forget(localFile)
            const end = Object.assign({ id: writer.transfers.idAt(row), outcome: outcome, message: result }, write)
            if (outcome === writer.outcomeChanged || outcome === writer.outcomeNotKnown || outcome === writer.outcomePartial) {
                writer.askAbout(end)
            } else if (state !== writer.stateWritten && state !== writer.stateCancelled) {
                const prefix = qsTr("Not written: ")
                const reason = result.startsWith(prefix) ? result.substring(prefix.length) : result
                end.message = qsTr("%1. The device's %2 is unchanged.")
                    .arg(reason.charAt(0).toUpperCase() + reason.substring(1)).arg(writer.nameOf(end.devicePath))
                writer.askAbout(end)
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
        // The connection and the project it is asked of.
        property var asked: ({})
        readonly property string over: visible && viewer ? writer.whyNotNow(viewer, asked) : ""
        readonly property var content: viewer ? viewer.content : null
        readonly property bool known: !!content && content.hasReference
        readonly property string name: content ? writer.nameOf(content.devicePath) : ""
        readonly property bool yours: !!content && writer.whoseIs(content.localFile) === "yours"
        readonly property string to: writer.deviceName.length > 0 ? writer.deviceName : writer.place.length > 0 ? qsTr("the device on %1").arg(writer.place) : qsTr("the device")
        title: (yours ? qsTr("Write your copy of %1 to %2?") : qsTr("Write %1 to %2?")).arg(name).arg(to)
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
                      ? qsTr("The device's bytes are not known, so the difference cannot be counted. The whole file, %1, is sent to the device's %2.")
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
                objectName: "writeToDeviceUnsure"
                visible: text.length > 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.warning
                text: question.visible && question.content ? writer.unsureOf(question.content.localFile) : ""
            }
            Label {
                visible: !!question.content && question.content.modified
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Unsaved edits are saved on this computer first.")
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
            OverLabel { text: question.over }
        }
        onOpened: {
            standardButton(Dialog.Ok).text = known ? qsTr("Write to the device") : qsTr("Write anyway")
            standardButton(Dialog.Ok).enabled = Qt.binding(() => question.over.length === 0)
            standardButton(Dialog.Cancel).forceActiveFocus(Qt.TabFocusReason)
        }
        onAccepted: writer.start(viewer, asked)
        onClosed: Qt.callLater(writer.showNext)
    }

    // What a dialog says when nothing can follow any more.
    component OverLabel: Label {
        visible: text.length > 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.warning
        Accessible.role: Accessible.AlertMessage
    }

    Dialog {
        id: conflict
        objectName: "writeToDeviceConflict"
        parent: Overlay.overlay
        anchors.centerIn: parent
        // Three buttons, the longest "Open the device's version", side by side.
        width: Math.max(300, Math.min(640, (parent ? parent.width : 640) - 32))
        modal: true
        property var end: ({ devicePath: "", outcome: 0 })
        // What the record of the copy says the device's file was; empty when
        // it cannot be asked: the tab was closed while this waited.
        property string label: ""
        readonly property string devicePath: end.devicePath
        // Changed since it was read (true), or never read here (false).
        readonly property bool known: end.outcome === writer.outcomeChanged
        readonly property string over: visible ? writer.whyOver(end) : ""
        readonly property string notAgain: visible ? writer.whyNotAgain(end) : ""
        function show(next) {
            const viewer = writer.viewerFor(next.localFile)
            end = next
            label = viewer && viewer.content && viewer.content.hasReference ? viewer.content.referenceLabel : ""
            open()
        }
        // It may be another device: only an address is known of it.
        readonly property bool unsaid: end.unsaid === true
        title: known ? (unsaid ? qsTr("The device's %1 is not the one that was read") : qsTr("The device's %1 has changed")).arg(writer.nameOf(devicePath))
                     : qsTr("The device's %1 is not known").arg(writer.nameOf(devicePath))
        ColumnLayout {
            width: parent.width
            spacing: Type.padding
            Label {
                readonly property bool still: conflict.notAgain.length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: !conflict.known
                      ? (still ? qsTr("What %1 was is not known, so it cannot be compared. Writing replaces the device's version with this copy.")
                               : qsTr("What %1 was is not known, so nothing was written."))
                            .arg(conflict.devicePath)
                    : conflict.label.length > 0
                      ? (still ? qsTr("%1 is different now from %2. Writing replaces the device's version with this copy.")
                               : qsTr("%1 was different from %2, so nothing was written."))
                            .arg(conflict.devicePath).arg(conflict.label)
                    : conflict.unsaid
                      ? (still ? qsTr("%1 is different now from what was read. Writing replaces the device's version with this copy.")
                               : qsTr("%1 was different from what was read, so nothing was written."))
                            .arg(conflict.devicePath)
                      : (still ? qsTr("%1 has changed on the device since it was read. Writing replaces the device's version with this copy.")
                               : qsTr("%1 had changed on the device since it was read, so nothing was written."))
                            .arg(conflict.devicePath)
            }
            Label {
                objectName: "writeToDeviceEither"
                visible: conflict.unsaid
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.warning
                text: conflict.known ? qsTr("It was changed there, or this is another device: it does not say which one it is.")
                                     : qsTr("This device does not say which one it is.")
            }
            OverLabel { text: conflict.notAgain }
        }
        footer: DialogButtonBox {
            // The safe way on is the primary one; writing over the device's
            // change is a plain button, and Cancel has the keyboard.
            Button {
                objectName: "writeToDeviceOpenVersion"
                text: qsTr("Open the device's version")
                enabled: conflict.over.length === 0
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
                enabled: conflict.notAgain.length === 0
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: conflict.accept()
            }
            Button {
                id: conflictCancel
                text: conflict.notAgain.length === 0 ? qsTr("Cancel") : qsTr("Close")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onOpened: conflictCancel.forceActiveFocus(Qt.TabFocusReason)
        onAccepted: writer.writeAgain(end)
        onClosed: Qt.callLater(writer.showNext)
    }

    Dialog {
        id: partial
        objectName: "writeToDevicePartial"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(300, Math.min(500, (parent ? parent.width : 500) - 32))
        modal: true
        property var end: ({ devicePath: "", message: "" })
        readonly property string notAgain: visible ? writer.whyNotAgain(end) : ""
        function show(next) {
            end = next
            open()
        }
        title: qsTr("Writing %1 stopped part way").arg(writer.nameOf(end.devicePath))
        ColumnLayout {
            width: parent.width
            spacing: Type.padding
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.error
                text: partial.end.message
                Accessible.role: Accessible.AlertMessage
            }
            OverLabel { text: partial.notAgain }
        }
        footer: DialogButtonBox {
            Button {
                objectName: "writeToDeviceAgain"
                text: qsTr("Write again")
                enabled: partial.notAgain.length === 0
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            Button {
                id: partialClose
                text: qsTr("Close")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onOpened: partialClose.forceActiveFocus(Qt.TabFocusReason)
        onAccepted: writer.writeAgain(end)
        onClosed: Qt.callLater(writer.showNext)
    }

    Dialog {
        id: notWritten
        objectName: "writeToDeviceNotWritten"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.max(300, Math.min(500, (parent ? parent.width : 500) - 32))
        modal: true
        property var end: ({ devicePath: "", message: "" })
        function show(next) {
            end = next
            open()
        }
        title: qsTr("%1 was not written").arg(writer.nameOf(end.devicePath))
        standardButtons: Dialog.Close
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: notWritten.end.message
            }
        }
        onClosed: Qt.callLater(writer.showNext)
    }
}
