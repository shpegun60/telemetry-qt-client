// Rename the device: the name in its identity file, written, kept when the
// device can keep it, and read back - the device decides what it serves. The
// field starts with the present name, selected, and says as it is typed why a
// name cannot be used and how many of its bytes are taken. The end is said in
// the dialog: renamed, and where its folder here is; or why not, and the name
// can be tried again. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "renameDeviceDialog"
    required property QtObject session
    // Whether changes to the device are allowed now: its name is a file of it too.
    property bool allowChanges: true
    // The device's folder here once renamed, as { name, followed }: the host
    // asks for it, which renames it when nothing in it is open, and says
    // whether it now carries the device's name.
    property var folderAfter: function() { return ({ name: "", followed: false }) }
    // The workspace's history (UR-1): a rename is never a step; the first
    // Ctrl+Z after it says so.
    property var history: null

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(320, Math.min(520, (parent ? parent.width : 520) - 32))
    modal: true
    // While the device answers, it stays open.
    closePolicy: running ? Popup.NoAutoClose : Popup.CloseOnEscape
    title: qsTr("Rename the device")

    // ConnectionSession.RenameResult, as numbers.
    readonly property int resultRenamed: 0
    readonly property int resultUntilRestart: 1
    readonly property int resultNotKept: 2
    readonly property int resultNotRenamed: 3
    readonly property int resultUnconfirmed: 4

    property bool running: false
    property bool done: false
    property string outcome: ""
    property bool failed: false
    readonly property string typed: nameField.text
    readonly property bool unchanged: typed === session.deviceName
    readonly property string problem: !allowChanges && !running && !done ? qsTr("changes to the device are locked") : unchanged ? "" : session.nameProblem(typed)
    readonly property int bytes: {
        try {
            return encodeURIComponent(typed).replace(/%[0-9A-F]{2}/g, "x").length
        } catch (error) {
            return session.maxNameBytes + 1
        }
    }
    // A space at the end while a word is still being typed is not shown as a
    // problem; Rename stays off until the name ends.
    readonly property bool typingSpace: typed.endsWith(" ") && typed.trim().length > 0
                                        && session.nameProblem(typed.trim()).length === 0
    // The device the dialog was opened for; another one connected closes it.
    property string openedFor: ""
    readonly property bool canRename: !running && !done && !unchanged && problem.length === 0 && session.renamable

    function rename() {
        if (!canRename)
            return
        failed = false
        outcome = ""
        if (!session.rename(typed)) {
            failed = true
            outcome = qsTr("Not renamed: the device cannot be renamed now.")
            Qt.callLater(settleFocus)
            return
        }
        if (history)
            history.noteIrreversible(qsTr("Renaming the device to %1 is not undone; rename it again to go back.")
                                     .arg(typed))
        running = true
    }
    // Where its folder is now: named after it, or as it was while something
    // in it is open.
    function folderSentence() {
        const folder = folderAfter()
        if (folder.name.length === 0)
            return ""
        return folder.followed ? qsTr("Its folder in the project is now %1.").arg(folder.name)
                               : qsTr("Its folder in the project stays %1 while something in it is open; it is still found by its ID.").arg(folder.name)
    }
    // Back to the field after a failure; to Close after a rename.
    function settleFocus() {
        if (done) {
            closeButton.forceActiveFocus(Qt.TabFocusReason)
        } else {
            nameField.forceActiveFocus(Qt.TabFocusReason)
            nameField.selectAll()
        }
    }

    Connections {
        target: dialog.session
        enabled: dialog.visible && !dialog.running && !dialog.done
        function onIdentityChanged() {
            if (dialog.session.deviceId !== dialog.openedFor)
                dialog.close()
        }
    }
    Connections {
        target: dialog.session
        enabled: dialog.running
        function onRenameFinished(result, problem) {
            dialog.running = false
            const name = dialog.session.deviceName
            if (result === dialog.resultRenamed) {
                dialog.done = true
                dialog.outcome = qsTr("Renamed to %1. %2").arg(name).arg(dialog.folderSentence())
            } else if (result === dialog.resultUntilRestart) {
                dialog.done = true
                dialog.outcome = qsTr("Renamed to %1 until the device restarts. %2").arg(name).arg(dialog.folderSentence())
            } else if (result === dialog.resultNotKept) {
                dialog.done = true
                dialog.outcome = qsTr("Renamed to %1, but %2. %3").arg(name).arg(problem).arg(dialog.folderSentence())
            } else if (result === dialog.resultUnconfirmed) {
                dialog.failed = true
                dialog.outcome = qsTr("Rename not confirmed: %1. Connect again to see the device's name.").arg(problem)
            } else {
                dialog.failed = true
                dialog.outcome = qsTr("Not renamed: %1.").arg(problem)
            }
            Qt.callLater(dialog.settleFocus)
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: Type.padding
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("ID %1 stays the same. Programs that connect later see the new name.").arg(dialog.session.deviceId)
        }
        TextField {
            id: nameField
            objectName: "renameDeviceName"
            Layout.fillWidth: true
            enabled: !dialog.running && !dialog.done
            selectByMouse: true
            Accessible.name: qsTr("The device's name")
            onAccepted: dialog.rename()
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !dialog.done
            Label {
                objectName: "renameDeviceProblem"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.error
                text: dialog.problem.length > 0 && !dialog.typingSpace
                      ? qsTr("%1.").arg(dialog.problem.charAt(0).toUpperCase() + dialog.problem.substring(1)) : ""
                Accessible.role: Accessible.AlertMessage
            }
            Label {
                objectName: "renameDeviceBytes"
                color: dialog.bytes > dialog.session.maxNameBytes ? Theme.error : Theme.textMuted
                text: qsTr("%1 of %2 bytes").arg(dialog.bytes).arg(dialog.session.maxNameBytes)
            }
        }
        Label {
            visible: !dialog.session.keepsName
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: qsTr("This device keeps a name only until it restarts.")
        }
        Label {
            objectName: "renameDeviceOutcome"
            visible: dialog.running || dialog.outcome.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: dialog.failed ? Theme.error : Theme.textPrimary
            text: dialog.running ? qsTr("Renaming the device…") : dialog.outcome
            Accessible.role: dialog.failed ? Accessible.AlertMessage : Accessible.StaticText
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "renameDeviceButton"
            text: qsTr("Rename")
            visible: !dialog.done
            enabled: dialog.canRename
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: dialog.rename()
        }
        Button {
            id: closeButton
            objectName: "renameDeviceClose"
            text: dialog.done ? qsTr("Close") : qsTr("Cancel")
            enabled: !dialog.running
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }

    onAboutToShow: {
        running = false
        done = false
        failed = false
        outcome = ""
        nameField.text = session.deviceName
        openedFor = session.deviceId
    }
    onOpened: {
        nameField.selectAll()
        nameField.forceActiveFocus(Qt.TabFocusReason)
    }
}
