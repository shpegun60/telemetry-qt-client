// Clear recordings: deletes the open project's recordings after asking, with
// what goes and how much, and says what happened. While recording it refuses
// and says why: clearing never stops a recording. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "clearRecordingsDialog"
    // ProjectRecordings: survey(), clear(root), clearing, result, error.
    required property QtObject recordings
    // What was cleared, for the window's Log; complete when nothing stayed.
    signal finished(string text, bool complete)
    // The survey the question was asked with.
    property var asked: ({})
    // Asked, then clearing (working), then done: the result is shown.
    property bool working: false
    property bool done: false
    property string outcome: ""
    readonly property string refusal: asked.refusal || ""
    readonly property int runs: asked.runs || 0
    readonly property int files: asked.recordings || 0
    readonly property int others: asked.others || 0
    readonly property bool empty: files === 0
    readonly property bool canClear: !working && !done && refusal.length === 0 && !empty
    readonly property string question: {
        const runText = runs === 1 ? qsTr("1 run") : qsTr("%L1 runs").arg(runs)
        const fileText = files === 1 ? qsTr("1 recording file") : qsTr("%L1 recording files").arg(files)
        return qsTr("Deletes %1 in %2, %3 on disk.").arg(runText).arg(fileText).arg(asked.size || "")
    }

    function ask() {
        asked = recordings.survey()
        working = false
        done = false
        outcome = ""
        open()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    // A width of its own: a text that changes with the counts would
    // otherwise resize the dialog round its buttons.
    width: Math.min(Type.bodyPixels * 30, parent ? parent.width - 2 * Type.groupSpacing : Type.bodyPixels * 30)
    modal: true
    closePolicy: working ? Popup.NoAutoClose : Popup.CloseOnEscape
    title: done ? qsTr("Clear recordings")
         : refusal.length > 0 ? qsTr("The recordings can't be cleared now")
         : empty ? qsTr("This project has no recordings")
         : qsTr("Clear this project's recordings?")

    Connections {
        target: dialog.recordings
        function onCleared(complete) {
            dialog.outcome = dialog.recordings.result
            dialog.working = false
            dialog.done = true
            dismiss.forceActiveFocus(Qt.OtherFocusReason)
            dialog.finished(dialog.outcome, complete)
        }
    }
    // In a layout: a wrapped label straight in a dialog loops its implicit
    // height through the popup's content size.
    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label {
            objectName: "clearRecordingsText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.textPrimary
            text: dialog.done ? dialog.outcome
                : dialog.working ? qsTr("Clearing the recordings…")
                : dialog.refusal.length > 0 ? dialog.refusal
                : dialog.empty ? qsTr("There is nothing to clear.")
                : dialog.question
        }
        Label {
            objectName: "clearRecordingsNote"
            Layout.fillWidth: true
            visible: dialog.canClear
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: qsTr("They can't be restored. The project's other files stay.")
        }
        Label {
            objectName: "clearRecordingsOthers"
            Layout.fillWidth: true
            visible: !dialog.working && !dialog.done && dialog.others > 0
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: dialog.others === 1 ? qsTr("1 other database in a recordings folder is not a recording and stays.")
                : qsTr("%L1 other databases in recordings folders are not recordings and stay.").arg(dialog.others)
        }
    }
    footer: DialogButtonBox {
        // Drawn in the danger colour, not the accent. An action, not the
        // destructive role: that role closes the dialog, which stays to say
        // what was cleared.
        Button {
            objectName: "clearRecordingsConfirm"
            text: qsTr("Clear recordings")
            visible: dialog.canClear
            palette.buttonText: Theme.error
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                dialog.working = true
                if (!dialog.recordings.clear(dialog.asked.root || "")) {
                    dialog.outcome = dialog.recordings.error
                    dialog.working = false
                    dialog.done = true
                }
            }
        }
        Button {
            id: dismiss
            objectName: "clearRecordingsCancel"
            text: dialog.canClear ? qsTr("Cancel") : qsTr("Close")
            enabled: !dialog.working
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
    // Cancel has the focus, so Enter keeps the recordings.
    onOpened: dismiss.forceActiveFocus(Qt.TabFocusReason)
}
