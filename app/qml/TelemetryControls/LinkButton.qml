// An action drawn as a link that the keyboard reaches too: underlined text, a
// 24 px target, and the focus frame of the lists. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic

Basic.ToolButton {
    id: link
    property color tint: "#ffd2d2"
    implicitHeight: 24
    leftPadding: 4
    rightPadding: 4
    topPadding: 0
    bottomPadding: 0
    focusPolicy: Qt.StrongFocus
    contentItem: Label {
        text: link.text
        font.underline: true
        color: link.tint
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 4
        color: link.down ? "#233349" : link.hovered ? "#1f2b3a" : "transparent"
        border.width: link.visualFocus ? 2 : 0
        border.color: "#6fd4bf"
    }
}
