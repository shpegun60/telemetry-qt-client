// Lines to type or to copy: broken between words where they are too long, copied as they are. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Rectangle {
    id: code
    property string lines
    // The rows as they are shown; the first two stand beside the button.
    function folded(room, beside) {
        let count = 0
        return lines.split("\n").map(line => {
            const start = line.match(/^ */)[0]
            const rows = [start]
            for (const word of line.substring(start.length).split(" ")) {
                const last = rows[rows.length - 1]
                if (last.trim().length > 0 && last.length + 1 + word.length > (count + rows.length <= 2 ? beside : room))
                    rows.push(start + "    " + word) // untranslated: the indent of a line that goes on
                else
                    rows[rows.length - 1] = last.trim().length > 0 ? last + " " + word : last + word
            }
            count += rows.length
            return rows.join("\n")
        }).join("\n")
    }
    Layout.fillWidth: true
    implicitHeight: Math.max(copy.height + 2 * Type.tight, shown.implicitHeight + 2 * Type.padding)
    color: Theme.surfaceWindow
    border.color: Theme.outlineVariant
    radius: Type.radius
    TextEdit {
        id: shown
        objectName: "codeText"
        x: Type.groupSpacing
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - 2 * x
        readOnly: true
        selectByMouse: true
        activeFocusOnTab: false
        text: code.folded(Math.floor(width / one.advanceWidth("0")), Math.floor((width - copy.width) / one.advanceWidth("0")))
        textFormat: TextEdit.PlainText
        wrapMode: TextEdit.WrapAnywhere
        color: Theme.textPrimary
        selectionColor: Theme.stateSelected
        selectedTextColor: Theme.selectedForeground
        font.family: Type.fixedFamily
        font.pointSize: Type.caption
        Accessible.role: Accessible.StaticText
        Accessible.name: code.lines
        FontMetrics { id: one; font: shown.font }
    }
    Button {
        id: copy
        objectName: "codeCopy"
        property bool done: false
        text: done ? qsTr("Copied") : qsTr("Copy")
        anchors { right: parent.right; top: parent.top; margins: Type.tight }
        Accessible.description: code.lines
        onClicked: {
            Clipboard.setText(code.lines)
            done = true
            again.restart()
        }
        Timer { id: again; interval: 1500; onTriggered: copy.done = false }
    }
}
