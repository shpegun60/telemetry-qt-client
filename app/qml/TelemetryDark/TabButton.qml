// Telemetry's own compact tab style: one control-high row, caption type, the
// current tab in DemiBold with a 2 px accent underline (WINDOW_LAYOUT.md). A
// document's tab (`documentTab`, the Viewer's files) has no fill and no frame:
// its accent line alone marks the current one, so the files read apart from
// the dock's tabs above them.
import QtQuick
import Telemetry.UX
import QtQuick.Templates as T

T.TabButton {
    id: tab
    property bool documentTab: false
    // As wide as the text and the paddings (a close button's room included),
    // from 3 to 10 control heights: a name is cut only when there is no room.
    implicitWidth: Math.min(Type.controlHeight * 10,
                            Math.max(Type.controlHeight * 3, label.implicitWidth + leftPadding + rightPadding))
    implicitHeight: Type.controlHeight
    leftPadding: Type.groupSpacing
    rightPadding: Type.groupSpacing
    topPadding: 0
    bottomPadding: 0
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
        color: tab.documentTab ? (tab.hovered && !tab.checked ? Theme.stateHover : "transparent")
             : tab.checked ? Theme.buttonFill : tab.hovered ? Theme.stateHover : Theme.surfaceBar
        border.color: tab.visualFocus ? Theme.focusRing : Theme.outlineVariant
        border.width: tab.documentTab && !tab.visualFocus ? 0 : 1
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 2
            color: Theme.accent
            visible: tab.checked
        }
    }
}
