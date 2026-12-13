// The tabs of a dock group, loaded by KDDockWidgets through the program's view
// factory (App.cpp): each tab as wide as its title (TelemetryDark TabButton),
// left-aligned on the title-bar colour, so a group's tab row reads as a
// lone dock's title bar does. A tab group has no title bar, so each tab carries
// its own close cross. More tabs than the group is wide scroll inside the bar,
// the current one in view, each cross with its tab. getTabAtIndex and getTabIndexAtPosition are what
// KDDockWidgets asks of a tab bar while a tab is dragged. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import Telemetry.UX
import "qrc:/kddockwidgets/qtquick/views/qml/" as KDDW

KDDW.TabBarBase {
    id: root
    implicitHeight: tabBar.implicitHeight
    // The tab under the pointer, from KDDockWidgets: its drag area takes the hover.
    property int hoveredTab: -1
    readonly property int crossSize: Math.round(Type.controlHeight * 0.75)

    function getTabAtIndex(index) {
        return tabs.itemAt(index)
    }
    function getTabIndexAtPosition(globalPoint) {
        // A tab scrolled out of the bar is not under the pointer.
        if (!tabBar.contains(tabBar.mapFromGlobal(globalPoint.x, globalPoint.y)))
            return tabBar.currentIndex
        for (let i = 0; i < tabs.count; ++i) {
            const tab = tabs.itemAt(i)
            if (tab && tab.contains(tab.mapFromGlobal(globalPoint.x, globalPoint.y)))
                return i
        }
        return tabBar.currentIndex
    }

    onCurrentTabIndexChanged: tabBar.currentIndex = root.currentTabIndex
    Connections {
        target: root.tabBarCpp
        function onHoveredTabIndexChanged(index) { root.hoveredTab = index }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.surfaceTitleBar
    }
    TabBar {
        id: tabBar
        width: parent.width
        clip: true
        position: root.groupCpp && root.groupCpp.tabsAtBottom ? TabBar.Footer : TabBar.Header
        onCurrentIndexChanged: root.currentTabIndex = currentIndex
        Repeater {
            id: tabs
            model: root.groupCpp ? root.groupCpp.tabBar.dockWidgetModel : 0
            TabButton {
                required property int index
                required property string title
                readonly property int tabIndex: index
                text: title
                width: implicitWidth
                // Room for the close cross at the tab's end.
                rightPadding: Type.padding + root.crossSize
            }
        }
    }
    // The crosses sit above KDDockWidgets' drag area (z 10), each at its tab's
    // end; the tabs stay under it, so a tab still drags.
    Item {
        anchors.fill: parent
        clip: true
        z: root.mouseAreaZ + 1
        Repeater {
            model: tabs.count
            T.AbstractButton {
                id: cross
                required property int index
                readonly property Item tab: tabs.count > index ? tabs.itemAt(index) : null
                objectName: "dockTabClose"
                visible: !!tab && (index === tabBar.currentIndex || index === root.hoveredTab || hovered)
                width: root.crossSize
                height: root.crossSize
                // The bar's list scrolls when its tabs do not fit.
                x: tab ? tabBar.x + tab.x - tabBar.contentItem.contentX + tab.width - width - Type.tight : 0
                y: Math.round((root.height - height) / 2)
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                text: tab ? qsTr("Close %1").arg(tab.text) : ""
                Accessible.role: Accessible.Button
                Accessible.name: text
                ToolTip.visible: hovered
                ToolTip.delay: 700
                ToolTip.text: text
                onClicked: if (root.tabBarCpp) root.tabBarCpp.closeAtIndex(index)
                background: Rectangle {
                    radius: Type.radius
                    color: cross.down ? Theme.statePressed : cross.hovered ? Theme.stateHover : "transparent"
                }
                contentItem: Label {
                    text: "×"
                    font.pixelSize: Math.round(Type.bodyPixels * 1.15)
                    color: cross.hovered ? Theme.textPrimary : Theme.textMuted
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
