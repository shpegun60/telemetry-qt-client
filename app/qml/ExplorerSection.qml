// One compact, keyboard-accessible section of the Files explorer. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import Telemetry.UX

FocusScope {
    id: section
    required property string title
    property string subtitle: ""
    // Shown over the header while it is hovered: what the subtitle stands for.
    property string subtitleTip: ""
    property string countText: ""
    property bool expanded: true
    property bool actionsPinned: false
    property bool working: false
    property real progress: -1
    readonly property real headerHeight: Type.rowHeight
    default property alias contentData: body.data
    property alias headerActions: tools.data

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        height: section.headerHeight
        color: Theme.surfaceBar
        RowLayout {
            anchors.fill: parent
            spacing: 0
            Basic.ToolButton {
                id: fold
                objectName: "explorerSectionToggle"
                Layout.fillWidth: true
                Layout.fillHeight: true
                padding: Type.tight
                focusPolicy: Qt.StrongFocus
                onClicked: section.expanded = !section.expanded
                contentItem: RowLayout {
                    spacing: Type.spacing
                    Chevron {
                        Layout.preferredWidth: Type.iconSize
                        Layout.preferredHeight: Type.iconSize
                        open: section.expanded
                        color: Theme.textSecondary
                    }
                    Label {
                        text: section.title
                        color: Theme.textPrimary
                        font.weight: Type.headingWeight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: section.subtitle
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: Theme.textSecondary
                        font.pointSize: Type.caption
                    }
                }
                background: Rectangle {
                    color: fold.down ? Theme.statePressed : fold.hovered ? Theme.stateHover : "transparent"
                    border.width: fold.visualFocus ? 2 : 0
                    border.color: Theme.focusRing
                }
                Accessible.name: section.expanded ? qsTr("Collapse %1").arg(section.title)
                                                 : qsTr("Expand %1").arg(section.title)
                ToolTip.visible: hovered && section.subtitleTip.length > 0
                ToolTip.delay: 600
                ToolTip.text: section.subtitleTip
            }
            Row {
                id: tools
                Layout.preferredWidth: childrenRect.width
                Layout.fillHeight: true
                spacing: 0
                // Keep the slots stable when the pointer leaves the header.
                opacity: section.actionsPinned || sectionHover.hovered || section.activeFocus ? 1 : 0
                enabled: section.actionsPinned || sectionHover.hovered || section.activeFocus
            }
            // The count at the header's right edge, the same x in every
            // section whatever tools it has.
            Label {
                objectName: "explorerSectionCount"
                visible: section.countText.length > 0
                Layout.rightMargin: Type.groupSpacing
                Layout.leftMargin: Type.spacing
                text: section.countText
                color: Theme.textMuted
                font.pointSize: Type.caption
            }
        }
        HoverHandler { id: sectionHover }
    }
    ProgressLine {
        anchors.left: parent.left
        anchors.right: parent.right
        y: section.headerHeight - thickness
        thickness: 2
        running: section.working
        progress: section.progress
        description: qsTr("Importing a file into the project")
        valueText: qsTr("%1% complete").arg(Math.round(section.progress * 100))
    }
    Item {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: section.headerHeight
        anchors.bottom: parent.bottom
        visible: section.expanded
        clip: true
    }
}
