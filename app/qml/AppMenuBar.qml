// The menu bar: File, View, Device, Help. It acts through the connection's
// controller and the provider it is given, and asks the window for the rest. MIT.
import QtQuick
import QtQuick.Controls

MenuBar {
    id: bar
    required property QtObject controller
    required property QtObject session
    required property QtObject provider
    // {name, dock} for View, and for View > Advanced.
    required property var panels
    required property var advancedPanels
    signal panelToggled(var dock, var item)
    signal findRequested()
    signal resetLayoutRequested()
    signal methodWindowRequested()
    signal pollingToggled()
    signal aboutRequested()
    signal exitRequested()

    Menu {
        title: "&File"
        MenuItem {
            text: bar.controller.recoveryPending ? "&Reconnect" : "&Connect"
            enabled: !bar.controller.linkBusy
                     && (bar.controller.recoveryPending || bar.controller.selectionProblem.length === 0)
            onTriggered: bar.controller.recoveryPending ? bar.controller.retry()
                                                              : bar.controller.connectSelected()
        }
        MenuItem { text: "&Disconnect"; enabled: bar.controller.linkBusy; onTriggered: bar.session.disconnect() }
        MenuSeparator {}
        MenuItem { text: "E&xit"; onTriggered: bar.exitRequested() }
    }
    Menu {
        title: "&View"
        Repeater {
            model: bar.panels
            delegate: MenuItem {
                required property var modelData
                text: modelData.name
                checkable: true
                checked: modelData.dock.isOpen
                onTriggered: bar.panelToggled(modelData.dock, this)
            }
        }
        Menu {
            title: "&Advanced"
            Repeater {
                model: bar.advancedPanels
                delegate: MenuItem {
                    required property var modelData
                    text: modelData.name
                    checkable: true
                    checked: modelData.dock.isOpen
                    onTriggered: bar.panelToggled(modelData.dock, this)
                }
            }
        }
        MenuSeparator {}
        MenuItem { text: "&Find endpoint\tCtrl+K"; onTriggered: bar.findRequested() }
        MenuItem { text: "&Reset layout"; onTriggered: bar.resetLayoutRequested() }
    }
    Menu {
        title: "&Device"
        // The connection method's own window (the emulated device's settings),
        // only while connected with that method.
        MenuItem {
            objectName: "methodWindowItem"
            text: bar.controller.methodWindowOffered
                  ? "&" + bar.controller.activeMethod.deviceWindowTitle + "…" : ""
            visible: bar.controller.methodWindowOffered
            height: visible ? implicitHeight : 0
            onTriggered: bar.methodWindowRequested()
        }
        MenuSeparator { visible: bar.controller.methodWindowOffered; height: visible ? implicitHeight : 0 }
        MenuItem {
            text: "&Read all now\tF5"
            enabled: bar.session.ready && bar.provider.watchCount > 0 && !bar.provider.watchActive
            onTriggered: bar.provider.refreshWatch()
        }
        MenuItem {
            text: (bar.provider.watchActive ? "&Stop polling" : "&Start polling") + "\tCtrl+F5"
            enabled: bar.session.ready && bar.provider.watchCount > 0
            onTriggered: bar.pollingToggled()
        }
        MenuSeparator {}
        MenuItem {
            text: "&Allow changes and calls"
            checkable: true
            checked: bar.provider.allowMutations
            enabled: bar.session.ready && !bar.provider.busy
            onTriggered: {
                bar.provider.allowMutations = checked
                checked = Qt.binding(function() { return bar.provider.allowMutations })
            }
        }
    }
    Menu {
        title: "&Help"
        MenuItem { text: "&About Telemetry Client"; onTriggered: bar.aboutRequested() }
    }
}
