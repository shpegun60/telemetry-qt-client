// Rename the device. One name, and the dialog finds the place for it and says it before the press (ID-1): a
// device that keeps its name has it written into its identity file, kept and read back, and the device decides
// what it serves; one that keeps none is called so on this computer, in every program of this person, and
// nothing of it goes to the device. Never both. The field starts with the present name, selected, and says as
// it is typed why a name cannot be used and how many of its bytes are taken. Of the device the end is said in
// the dialog: renamed, and where its folder here is; a name given here stands in the header at once. Or why
// not, and the name can be tried again. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "../connection/Format.js" as Format

Dialog {
    id: dialog
    objectName: "renameDeviceDialog"
    required property QtObject session
    // The names given on this computer (DeviceNaming).
    required property QtObject naming
    // The connected device keeps no name: one for it stays here.
    readonly property bool here: naming.here
    // Whether changes to the device are allowed now: its name is a file of it too. A name here changes nothing of it.
    property bool allowChanges: true
    // The device's folder here once renamed, as { name, followed }: the host
    // asks for it, which renames it when nothing in it is open, and says
    // whether it now carries the device's name.
    property var folderAfter: function() { return ({ name: "", followed: false }) }
    // The workspace's history (UR-1): a rename is never a step; the first
    // Ctrl+Z after it says so.
    property var history: null
    // A name was given here, or taken away ("").
    signal called(string name)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(320, Math.min(520, (parent ? parent.width : 520) - 32))
    modal: true
    // While the device answers, it stays open.
    closePolicy: running ? Popup.NoAutoClose : Popup.CloseOnEscape
    title: qsTr("Rename the device")

    // ConnectionSession.RenameResult, as numbers.
    readonly property int resultRenamed: 0
    readonly property int resultNotKept: 2
    readonly property int resultNotRenamed: 3
    readonly property int resultUnconfirmed: 4

    property bool running: false
    property bool done: false
    property string outcome: ""
    property bool failed: false
    readonly property string typed: nameField.text
    // Here an empty field, or the device's own name, takes the one from here away again.
    readonly property bool takesAway: here && (typed.length === 0 || typed === session.deviceName)
    readonly property bool unchanged: !here ? typed === session.deviceName : takesAway ? naming.given.length === 0 : typed === naming.given
    readonly property int mostBytes: here ? 64 : session.maxNameBytes
    // The device's own rule, and that something of it can be seen, which the device does not ask.
    function problemOf(name) { return (here ? "" : session.nameProblem(name)) || naming.problemOf(name) }
    readonly property string problem: here ? (naming.problem.length > 0 ? naming.problem : unchanged || takesAway ? "" : problemOf(typed))
        : !allowChanges && !running && !done ? qsTr("changes to the device are locked") : unchanged ? "" : problemOf(typed)
    readonly property int bytes: {
        try {
            return encodeURIComponent(typed).replace(/%[0-9A-F]{2}/g, "x").length
        } catch (error) {
            return mostBytes + 1
        }
    }
    // A space at the end while a word is still being typed is not shown as a
    // problem; Rename stays off until the name ends.
    readonly property bool typingSpace: typed.endsWith(" ") && typed.trim().length > 0
                                        && problemOf(typed.trim()).length === 0
    // The device the dialog was opened for; another one connected closes it.
    property string openedFor: ""
    readonly property bool canRename: !running && !done && !unchanged && problem.length === 0 && (here || session.renamable)

    function rename() {
        if (!canRename)
            return
        failed = false
        outcome = ""
        if (here) {
            const name = takesAway ? "" : typed
            const why = naming.give(name)
            if (why.length > 0) {
                failed = true
                outcome = qsTr("Not renamed: %1.").arg(why)
                Qt.callLater(settleFocus)
                return
            }
            called(name)
            close()
            return
        }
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

    // The list cannot be read, for another program holds it or has broken it: as soon as it can, Rename can be pressed.
    Timer {
        interval: 500
        repeat: true
        running: dialog.visible && dialog.here && dialog.naming.problem.length > 0
        onTriggered: dialog.naming.look()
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
                // It has its name itself now: the one from here goes.
                const why = dialog.naming.given.length > 0 ? dialog.naming.give("") : ""
                dialog.done = true
                dialog.outcome = [qsTr("Renamed to %1.").arg(name), dialog.folderSentence(),
                                  why.length > 0 ? qsTr("The name it had on this computer is still in the list: %1.").arg(why) : ""]
                    .filter(part => part.length > 0).join(" ")
            } else if (result === dialog.resultNotKept) {
                dialog.done = true
                dialog.outcome = [Format.fill(qsTr("Renamed to %1, but %2."), name, problem), dialog.folderSentence()].filter(part => part.length > 0).join(" ")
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
        TextField {
            id: nameField
            objectName: "renameDeviceName"
            Layout.fillWidth: true
            enabled: !dialog.running && !dialog.done
            selectByMouse: true
            // What it is called without a name from here.
            placeholderText: dialog.here ? dialog.session.deviceName : ""
            Accessible.name: qsTr("The device's name")
            // Who only uses Tab hears it as well: where the name goes, and whose it is.
            Accessible.description: placeLabel.text + " " + idLabel.text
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
                color: dialog.bytes > dialog.mostBytes ? Theme.error : Theme.textMuted
                text: qsTr("%1 of %2 bytes").arg(dialog.bytes).arg(dialog.mostBytes)
            }
        }
        // Where the name goes, before the press; and whose it is.
        Label {
            id: placeLabel
            objectName: "renameDevicePlace"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: dialog.here ? qsTr("This device keeps no name, so it stays on this computer.")
                              : qsTr("Written into the device: every program sees it.")
        }
        Label {
            id: idLabel
            objectName: "renameDeviceId"
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            color: Theme.textSecondary
            text: qsTr("ID %1").arg(dialog.session.deviceId)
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
        naming.look()
        nameField.text = naming.given.length > 0 ? naming.given : session.deviceName
        openedFor = session.deviceId
    }
    onOpened: {
        nameField.selectAll()
        nameField.forceActiveFocus(Qt.TabFocusReason)
    }
}
