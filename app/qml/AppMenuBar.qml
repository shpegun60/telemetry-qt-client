// The menu bar: File, Edit, View, Device, Help. It acts through the
// connection's controller, the provider and the Viewer in front it is given,
// and asks the window for the rest. File carries what a Viewer tab's
// right-click menu does, for the file in front: a menu bar is where actions
// are found, a tab's menu the short way to them. MIT.
import QtQuick
import QtQuick.Controls
import Telemetry.UX

MenuBar {
    id: bar
    required property QtObject controller
    required property QtObject session
    required property QtObject provider
    // The FileViewer in front, or null: File's file actions and the Edit menu act on it.
    property var viewer: null
    // Write to the device: why not now (empty when it can), and whether it runs.
    property string writeBlocked: ""
    property bool writing: false
    signal writeRequested()
    // Device > Rename the device…
    signal renameRequested()
    readonly property var viewerContent: viewer ? viewer.content : null
    readonly property bool viewerReady: !!viewer && viewer.ready
    // Files open in the Viewer, for Close others.
    property int fileCount: 0
    signal closeOthersRequested()
    signal closeAllRequested()
    // {name, dock} for View, and for View > Advanced.
    required property var panels
    required property var advancedPanels
    signal panelToggled(var dock, var item)
    signal findRequested()
    signal resetLayoutRequested()
    // View > Zoom in, Zoom out, Reset zoom: the program's Zoom.
    property QtObject zoom: null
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
        MenuItem {
            objectName: "menuSave"
            // A device's file is saved to its copy here, never on the device.
            text: bar.viewerContent && bar.viewerContent.devicePath.length > 0 ? qsTr("&Save locally\tCtrl+S")
                                                                               : qsTr("&Save\tCtrl+S")
            enabled: !!bar.viewerContent && bar.viewerContent.modified && !bar.writing
            onTriggered: bar.viewer.save()
        }
        MenuItem {
            objectName: "menuWriteToDevice"
            text: qsTr("&Write to the device…")
            visible: !!bar.viewerContent && bar.viewerContent.devicePath.length > 0
            height: visible ? implicitHeight : 0
            enabled: !bar.writing && bar.writeBlocked.length === 0
            onTriggered: bar.writeRequested()
        }
        MenuItem {
            objectName: "menuSaveAs"
            text: qsTr("Save &as…\tCtrl+Shift+S")
            enabled: bar.viewerReady
            onTriggered: bar.viewer.saveAsRequested(bar.viewerContent.localFile)
        }
        MenuItem {
            objectName: "menuReload"
            text: qsTr("&Reload\tCtrl+R")
            enabled: !!bar.viewer && bar.viewer.reloadable && !bar.viewer.reading && !bar.writing
            onTriggered: bar.viewer.askReload()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuClose"
            text: qsTr("Clos&e\tCtrl+W")
            enabled: !!bar.viewer
            onTriggered: bar.viewer.closeRequested()
        }
        MenuItem {
            text: qsTr("Close o&thers")
            enabled: !!bar.viewer && bar.fileCount > 1
            onTriggered: bar.closeOthersRequested()
        }
        MenuItem {
            text: qsTr("Close a&ll\tCtrl+Shift+W")
            enabled: !!bar.viewer
            onTriggered: bar.closeAllRequested()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuCopyPath"
            text: qsTr("Copy &path\tAlt+Shift+C")
            enabled: !!bar.viewer && bar.viewer.shownPath.length > 0
            onTriggered: Clipboard.setText(bar.viewer.shownPath)
        }
        MenuItem {
            text: qsTr("Copy local pat&h")
            enabled: bar.viewerReady
            onTriggered: Clipboard.setText(bar.viewerContent.localFile)
        }
        MenuItem {
            text: qsTr("Show in &folder\tAlt+Shift+R")
            enabled: bar.viewerReady
            onTriggered: bar.viewer.showInFolderRequested(bar.viewerContent.localFile)
        }
        MenuItem {
            text: qsTr("Open in another pro&gram")
            enabled: bar.viewerReady
            onTriggered: bar.viewer.openExternallyRequested(bar.viewerContent.localFile)
        }
        MenuSeparator {}
        MenuItem { text: qsTr("E&xit"); onTriggered: bar.exitRequested() }
    }
    Menu {
        title: qsTr("&Edit")
        MenuItem {
            text: qsTr("&Undo\tCtrl+Z")
            enabled: !!bar.viewerContent && bar.viewerContent.canUndo && !bar.writing
            onTriggered: bar.viewerContent.undo()
        }
        MenuItem {
            text: qsTr("&Redo\tCtrl+Y")
            enabled: !!bar.viewerContent && bar.viewerContent.canRedo && !bar.writing
            onTriggered: bar.viewerContent.redo()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuPaste"
            text: qsTr("&Paste over the bytes\tCtrl+V")
            enabled: !!bar.viewerContent && bar.viewerContent.editing && !bar.writing
            onTriggered: bar.viewer.paste()
        }
        MenuItem {
            objectName: "menuReplace"
            text: qsTr("Repl&ace…\tCtrl+H")
            enabled: !!bar.viewerContent && bar.viewerContent.editing && !bar.writing
            onTriggered: bar.viewer.openReplace()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuEditBytes"
            text: bar.viewerContent && bar.viewerContent.editing ? qsTr("S&top editing the bytes") : qsTr("&Edit the bytes")
            enabled: !!bar.viewerContent && bar.viewerContent.loaded && bar.viewerContent.size > 0 && !bar.writing
            onTriggered: bar.viewerContent.editing ? bar.viewer.stopEditing() : bar.viewer.startEditing()
        }
        MenuItem {
            objectName: "menuRestore"
            text: qsTr("Restore the device's &version…")
            enabled: !!bar.viewer && bar.viewer.restorable && !bar.writing
            onTriggered: bar.viewer.askRestore()
        }
        MenuItem {
            text: qsTr("&Discard the changes…")
            enabled: !!bar.viewerContent && bar.viewerContent.modified && !bar.writing
            onTriggered: bar.viewer.askDiscard()
        }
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
        Menu {
            title: qsTr("&Zoom")
            MenuItem {
                text: qsTr("Zoom &in\tCtrl++")
                enabled: !!bar.zoom && bar.zoom.canZoomIn
                onTriggered: bar.zoom.zoomIn()
            }
            MenuItem {
                text: qsTr("Zoom &out\tCtrl+-")
                enabled: !!bar.zoom && bar.zoom.canZoomOut
                onTriggered: bar.zoom.zoomOut()
            }
            MenuItem {
                text: qsTr("&Reset zoom (%L1 %)\tCtrl+0").arg(bar.zoom ? bar.zoom.percent : 100)
                enabled: !!bar.zoom && bar.zoom.percent !== 100
                onTriggered: bar.zoom.reset()
            }
        }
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
        // The name in the device's identity file; the device must let itself
        // be renamed, and changes be allowed.
        MenuItem {
            objectName: "renameDeviceItem"
            text: qsTr("Re&name the device…")
            enabled: bar.session.renamable && bar.provider.allowMutations
            onTriggered: bar.renameRequested()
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
