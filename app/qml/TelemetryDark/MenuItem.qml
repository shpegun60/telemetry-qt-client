// Qt 6.12's menu label displays an Action's shortcut. Older file actions
// still carry their shortcut after a tab, right-aligned and muted. MIT.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Telemetry.UX

T.MenuItem {
    id: control

    readonly property int tabAt: text.indexOf("\t")
    // A menu with any checkable item keeps the check column on every item, so
    // their texts line up, as in a desktop menu.
    readonly property bool checkColumn: {
        const owner = control.menu
        if (!owner)
            return control.checkable
        for (let i = 0; i < owner.count; ++i) {
            const item = owner.itemAt(i)
            if (item && item.checkable && item.visible)
                return true
        }
        return false
    }
    readonly property string label: tabAt < 0 ? text : text.substring(0, tabAt)
    readonly property string shortcutText: !action && tabAt >= 0 ? text.substring(tabAt + 1) : ""

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: Type.spacing
    spacing: Type.spacing
    leftPadding: 12 + (control.checkColumn ? 20 : 0)
    rightPadding: 12 + (control.subMenu ? 20 : 0)

    Accessible.name: label.replace(/&(?!&)/g, "")
    Binding {
        target: control.Accessible
        property: "description"
        when: !control.action && control.tabAt >= 0
        value: control.shortcutText
    }

    contentItem: Item {
        implicitWidth: name.implicitWidth + (control.shortcutText.length > 0 ? 32 + keys.implicitWidth : 0)
        implicitHeight: Math.max(name.implicitHeight, keys.implicitHeight)

        MenuItemIconLabel {
            id: name
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: control.action ? parent.width : implicitWidth
            spacing: control.spacing
            mirrored: control.mirrored
            display: control.display
            alignment: Qt.AlignLeft
            icon: control.icon
            text: control.label
            font: control.font
            color: control.enabled ? Theme.textPrimary : Theme.textDisabled
            menuItem: control
        }
        Text {
            id: keys
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: control.shortcutText.length > 0
            text: control.shortcutText
            font.pointSize: Type.caption
            color: control.enabled ? Theme.textMuted : Theme.textDisabled
        }
    }

    indicator: Text {
        x: 12
        y: control.topPadding + (control.availableHeight - height) / 2
        visible: control.checked
        text: "✓"
        font: control.font
        color: control.enabled ? Theme.textPrimary : Theme.textDisabled
    }

    arrow: Text {
        x: control.width - width - 12
        y: control.topPadding + (control.availableHeight - height) / 2
        visible: control.subMenu
        text: "›"
        font: control.font
        color: control.enabled ? Theme.textSecondary : Theme.textDisabled
    }

    background: Rectangle {
        implicitWidth: 200
        implicitHeight: Type.rowHeight
        x: 1
        y: 1
        width: control.width - 2
        height: control.height - 2
        color: control.down ? Theme.statePressed : control.highlighted ? Theme.stateHover : "transparent"
    }
}
