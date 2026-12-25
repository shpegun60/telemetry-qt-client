// A row in the connection lists: a quiet background, the selection in the
// accent colour, a focus frame for the keyboard, and Enter as activation. Tab
// stops at each; a list whose keys move a current row of its own takes its
// rows out with Qt.NoFocus. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import Telemetry.UX

Basic.ItemDelegate {
    id: row
    signal activated()
    // A click leaves the keyboard where it was.
    focusPolicy: Qt.TabFocus
    // The keys are here: also when they came back by themselves, as to the row
    // of an attempt that failed.
    readonly property bool framed: visualFocus || (activeFocus && focusPolicy !== Qt.NoFocus)
    implicitHeight: Type.rowHeight
    // A row high: the text with a little room, never Basic's 8 px above and below.
    verticalPadding: 0
    horizontalPadding: Type.padding
    // A key held down is one press, whatever has come under it since: the
    // same row again, or the next one.
    Keys.onPressed: event => event.accepted = event.isAutoRepeat && event.key === Qt.Key_Space
    Keys.onReleased: event => event.accepted = event.isAutoRepeat && event.key === Qt.Key_Space
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) row.activated() }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) row.activated() }
    background: Rectangle {
        radius: Type.radius
        color: row.highlighted ? Theme.stateSelected : row.down ? Theme.statePressed
             : row.hovered ? Theme.stateHover : "transparent"
        border.width: row.framed ? 2 : 0
        border.color: Theme.focusRing
    }
}
