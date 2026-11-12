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
    signal deviceFolderRequested()
    // The Device menu is opening: the host says whether anything was downloaded.
    signal deviceMenuOpening()
    property bool downloadsExist: false
    signal pollingToggled()
    signal aboutRequested()
    // File › Open file…: a downloaded file, or any, in the Viewer.
    signal openFileRequested()
    signal exitRequested()

    // For telemetry-qt-client-checks: every menu title and item text, in order.
    function texts() {
        const out = []
        function walk(menu) {
            out.push(menu.title)
            for (let i = 0; i < menu.count; ++i) {
                const item = menu.itemAt(i)
                if (item && item.subMenu)
                    walk(item.subMenu)
                else if (item && item.text !== undefined && item.text.length > 0)
                    out.push(item.text)
            }
        }
        for (let i = 0; i < count; ++i)
            walk(menuAt(i))
        return out
    }

    Menu {
        title: qsTr("&File")
        MenuItem {
            text: bar.controller.recoveryPending ? qsTr("&Reconnect") : qsTr("&Connect")
            enabled: !bar.controller.linkBusy
                     && (bar.controller.recoveryPending || bar.controller.selectionProblem.length === 0)
            onTriggered: bar.controller.recoveryPending ? bar.controller.retry()
                                                              : bar.controller.connectSelected()
        }
        MenuItem { text: qsTr("&Disconnect"); enabled: bar.controller.linkBusy; onTriggered: bar.session.disconnect() }
        MenuSeparator {}
        MenuItem {
            objectName: "menuOpenFile"
            text: qsTr("&Open file…\tCtrl+O")
            onTriggered: bar.openFileRequested()
        }
        MenuSeparator {}
        MenuItem { text: qsTr("E&xit"); onTriggered: bar.exitRequested() }
    }
    Menu {
        title: qsTr("&View")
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
            title: qsTr("&Advanced")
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
        MenuItem { text: qsTr("&Find endpoint\tCtrl+K"); onTriggered: bar.findRequested() }
        MenuItem { text: qsTr("&Reset layout"); onTriggered: bar.resetLayoutRequested() }
    }
    Menu {
        title: qsTr("&Device")
        onAboutToShow: bar.deviceMenuOpening()
        // The connection method's own window (the emulated device's settings),
        // only while connected with that method.
        MenuItem {
            objectName: "methodWindowItem"
            text: bar.controller.methodWindowOffered
                  ? qsTr("&%1…").arg(bar.controller.activeMethod.deviceWindowTitle) : ""
            visible: bar.controller.methodWindowOffered
            height: visible ? implicitHeight : 0
            onTriggered: bar.methodWindowRequested()
        }
        MenuSeparator { visible: bar.controller.methodWindowOffered; height: visible ? implicitHeight : 0 }
        MenuItem {
            text: qsTr("&Read all now\tF5")
            enabled: bar.session.ready && bar.provider.watchCount > 0 && !bar.provider.watchActive
            onTriggered: bar.provider.refreshWatch()
        }
        MenuItem {
            text: bar.provider.watchActive ? qsTr("&Stop polling\tCtrl+F5") : qsTr("&Start polling\tCtrl+F5")
            enabled: bar.session.ready && bar.provider.watchCount > 0
            onTriggered: bar.pollingToggled()
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("&Allow changes and calls")
            checkable: true
            checked: bar.provider.allowMutations
            enabled: bar.session.ready && !bar.provider.busy
            onTriggered: {
                bar.provider.allowMutations = checked
                checked = Qt.binding(function() { return bar.provider.allowMutations })
            }
        }
        MenuSeparator {}
        // Where the devices' files are kept on this computer: the connected
        // device's folder, or all of them while not connected.
        MenuItem {
            objectName: "showDownloadsItem"
            text: bar.downloadsExist ? qsTr("Show &downloaded files")
                                     : qsTr("Show &downloaded files (nothing downloaded yet)")
            enabled: bar.downloadsExist
            onTriggered: bar.deviceFolderRequested()
        }
    }
    Menu {
        title: qsTr("&Help")
        MenuItem { text: qsTr("&About Telemetry Client"); onTriggered: bar.aboutRequested() }
    }
}
