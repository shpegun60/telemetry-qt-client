// The tab "Your programs": each against the device there is now. One stop of Tab: Up and Down take a
// program, Right or Enter opens it, Left closes it, Delete takes it off the list. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "Words.js" as Words

ColumnLayout {
    id: list
    required property var host
    readonly property QtObject programs: host.programs
    // The program that Tab comes to.
    property int current: 0
    // By folder: opened or closed by the person. Without a word of theirs those with changes stand open.
    property var opened: ({})
    spacing: Type.tight

    function isOpen(folder, state) { return opened[folder] !== undefined ? opened[folder] : state === "changed" }
    function setOpen(folder, on) { opened = Object.assign({}, opened, { [folder]: on }) }
    function keepOpen(folder) { setOpen(folder, true) }
    function toggle(row) {
        const at = rows.itemAt(row)
        if (at)
            setOpen(at.folder, !at.open)
    }
    function focusRow(row) {
        if (programs.count === 0)
            return empty.focusFirst()
        const at = rows.itemAt(Math.max(0, Math.min(row, programs.count - 1)))
        if (at)
            at.head.forceActiveFocus(Qt.TabFocusReason)
    }
    // The first that has changes, else the first.
    function focusFirst() {
        for (let row = 0; row < rows.count; ++row)
            if (rows.itemAt(row).standing === "changed")
                return focusRow(row)
        focusRow(0)
    }
    function takeOff(row) {
        programs.remove(row)
        Qt.callLater(() => focusRow(row))
    }
    function press(event, row) {
        const at = rows.itemAt(row)
        switch (event.key) {
        case Qt.Key_Up: focusRow(row - 1); break
        case Qt.Key_Down: focusRow(row + 1); break
        case Qt.Key_Home: focusRow(0); break
        case Qt.Key_End: focusRow(programs.count - 1); break
        case Qt.Key_Right: setOpen(at.folder, true); break
        case Qt.Key_Left: setOpen(at.folder, false); break
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space: if (!event.isAutoRepeat) toggle(row); break
        case Qt.Key_Delete: if (!event.isAutoRepeat) takeOff(row); break
        default: return
        }
        event.accepted = true
    }
    // "Add a program…" and "Find it…" have an answer.
    Connections {
        target: list.programs
        function onAnswered() {
            const said = list.programs.answer
            if (said.state === "added" || said.state === "moved" || said.state === "there-already") {
                list.keepOpen(list.programs.get(said.row).folder)
                Qt.callLater(() => list.focusRow(said.row))
            }
        }
    }

    ProblemBlock {
        objectName: "listProblem"
        said: list.programs.answer.state ? Words.answer(list.programs.answer) : null
        Layout.fillWidth: true
        Layout.bottomMargin: Type.groupSpacing
        onChosen: act => list.host.act(act)
    }
    ProblemBlock {
        id: empty
        objectName: "listEmpty"
        plain: true
        said: list.programs.count === 0
            ? { title: qsTr("No programs yet"), text: qsTr("Make one under New program. One made by hand, or taken from git, is as good: add its folder."),
                actions: [{ act: "new", text: qsTr("New program") }, { act: "add-other", text: qsTr("Add a program…") }] } : null
        Layout.fillWidth: true
        onChosen: act => list.host.act(act)
        function focusFirst() {
            const first = empty.nextItemInFocusChain(true)
            if (first)
                first.forceActiveFocus(Qt.TabFocusReason)
        }
    }
    Repeater {
        id: rows
        model: list.programs
        OwnProgramRow {
            host: list.host
            listing: list
            Layout.fillWidth: true
        }
    }
}
