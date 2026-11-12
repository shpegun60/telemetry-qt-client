// A row in the connection lists: a quiet background, the selection in the
// accent colour, a focus frame for the keyboard, and Enter as activation. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import Telemetry.UX

Basic.ItemDelegate {
    id: row
    signal activated()
    implicitHeight: Type.rowHeight
    // A row high: the text with a little room, never Basic's 8 px above and below.
    verticalPadding: 0
    horizontalPadding: Type.padding
    Keys.onReturnPressed: row.activated()
    Keys.onEnterPressed: row.activated()
    background: Rectangle {
        radius: Type.radius
        color: row.highlighted ? Theme.stateSelected : row.down ? Theme.statePressed
             : row.hovered ? Theme.stateHover : "transparent"
        border.width: row.visualFocus ? 2 : 0
        border.color: Theme.focusRing
    }
}
