// An action drawn as a link that the keyboard reaches too: underlined text, a
// 24 px target, and the focus frame of the lists. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import Telemetry.UX

Basic.ToolButton {
    id: link
    property color tint: Theme.errorLink
    implicitHeight: Type.rowHeight
    leftPadding: Type.tight
    rightPadding: Type.tight
    topPadding: 0
    bottomPadding: 0
    focusPolicy: Qt.StrongFocus
    contentItem: Label {
        text: link.text
        font: link.font
        color: link.tint
        verticalAlignment: Text.AlignVCenter
    }
    font.underline: true
    background: Rectangle {
        radius: 4
        color: link.down ? Theme.statePressed : link.hovered ? Theme.stateHover : "transparent"
        border.width: link.visualFocus ? 2 : 0
        border.color: Theme.focusRing
    }
}
