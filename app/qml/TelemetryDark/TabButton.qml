// Telemetry's own compact tab style, for the local docking experiment.
import QtQuick
import Telemetry.UX
import QtQuick.Templates as T

T.TabButton {
    id: tab
    implicitWidth: Math.max(110, label.implicitWidth + 32)
    implicitHeight: 40
    padding: 8
    font.pointSize: Type.caption
    font.weight: checked ? Font.DemiBold : Font.Normal
    contentItem: Text {
        id: label
        text: tab.text
        font: tab.font
        color: !tab.enabled ? Theme.textDisabled : tab.checked ? Theme.textPrimary : Theme.textSecondary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        color: tab.checked ? Theme.buttonFill : tab.hovered ? Theme.stateHover : Theme.surfaceBar
        border.color: tab.visualFocus ? Theme.focusRing : Theme.outlineVariant
        border.width: 1
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 3
            color: Theme.accent
            visible: tab.checked
        }
    }
}
