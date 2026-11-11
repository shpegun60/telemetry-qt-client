// A row in the connection lists: a quiet background, the selection in the
// accent colour, a focus frame for the keyboard, and Enter as activation. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic

Basic.ItemDelegate {
    id: row
    signal activated()
    implicitHeight: 30
    Keys.onReturnPressed: row.activated()
    Keys.onEnterPressed: row.activated()
    background: Rectangle {
        radius: 4
        color: row.highlighted ? "#215a68" : row.down ? "#233349" : row.hovered ? "#1f2b3a" : "transparent"
        border.width: row.visualFocus ? 2 : 0
        border.color: "#6fd4bf"
    }
}
