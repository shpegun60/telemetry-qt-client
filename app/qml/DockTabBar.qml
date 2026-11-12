// The tabs of a dock group, loaded by KDDockWidgets through the program's view
// factory (App.cpp): each tab as wide as its title (TelemetryDark TabButton),
// left-aligned on the title-bar colour, so a group's tab row reads as a
// lone dock's title bar does. getTabAtIndex and getTabIndexAtPosition are
// what KDDockWidgets asks of a tab bar while a tab is dragged. MIT.
import QtQuick
import QtQuick.Controls
import Telemetry.UX
import "qrc:/kddockwidgets/qtquick/views/qml/" as KDDW

KDDW.TabBarBase {
    id: root
    implicitHeight: tabBar.implicitHeight

    function getTabAtIndex(index) {
        return tabs.itemAt(index)
    }
    function getTabIndexAtPosition(globalPoint) {
        for (let i = 0; i < tabs.count; ++i) {
            const tab = tabs.itemAt(i)
            if (tab && tab.contains(tab.mapFromGlobal(globalPoint.x, globalPoint.y)))
                return i
        }
        return tabBar.currentIndex
    }

    onCurrentTabIndexChanged: tabBar.currentIndex = root.currentTabIndex

    Rectangle {
        anchors.fill: parent
        color: Theme.surfaceTitleBar
    }
    TabBar {
        id: tabBar
        width: parent.width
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
            }
        }
    }
}
