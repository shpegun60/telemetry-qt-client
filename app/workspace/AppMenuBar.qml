// The menu bar: File, Edit, View, Device, Help. It acts through the
// connection's controller, the provider and the Viewer in front it is given,
// and asks the window for the rest. File carries what a Viewer tab's
// right-click menu does, for the file in front: a menu bar is where actions
// are found, a tab's menu the short way to them. MIT.
import QtQuick
import QtQuick.Controls
import Telemetry.UX
import Telemetry.Client 1.0 as Client

MenuBar {
    id: bar
    required property QtObject controller
    required property QtObject session
    required property QtObject provider
    required property QtObject commands
    // The names given to devices on this computer (DeviceNaming).
    required property QtObject naming
    required property Action paletteAction
    // The window's UndoRouter (UR-1): Undo and Redo name the step they take,
    // of the history the keys were last in - the workspace's or a file's.
    required property UndoRouter router
    // The FileViewer in front, or null: File's file actions and the Edit menu act on it.
    property var viewer: null
    // Write to the device: why not now (empty when it can), and whether it runs.
    property string writeBlocked: ""
    // Whose the file in front is, where two of it are open: "device", "yours".
    property string writeWhose: ""
    readonly property bool writesCopy: writeWhose === "yours"
    property bool writing: false
    signal writeRequested()
    // Device > Rename the device…
    signal renameRequested()
    // Device > Export Modbus Map… (MB-1c): the connected device's map, or
    // without a connection the copy the project keeps, and it says of what and
    // from when that is (DeviceModelCopy's map).
    signal exportModbusRequested()
    property var keptModbus: null
    readonly property var viewerContent: viewer ? viewer.content : null
    readonly property bool viewerReady: !!viewer && viewer.ready
    // Why the file in front is not edited here (a file the connection makes or uses), or empty.
    readonly property string viewerReadOnly: viewerContent && viewerContent.readOnlyReason
                                             ? viewerContent.readOnlyReason : ""
    // Files open in the Viewer, for Close others.
    property int fileCount: 0
    signal closeOthersRequested()
    signal closeAllRequested()
    // {name, dock} for View, and for View > Advanced.
    required property var panels
    required property var advancedPanels
    signal panelToggled(var dock, var item)
    // How many values a closed panel still reads for itself; asked as View opens.
    property var readForClosed: function(dock) { return 0 }
    property int viewOpened: 0
    function panelText(panel) {
        void bar.viewOpened
        const text = panel.menuText || panel.name, count = bar.readForClosed(panel.dock)
        return count === 0 ? text
             : count === 1 ? qsTr("%1 (closed, still reads 1 value)").arg(text)
                           : qsTr("%1 (closed, still reads %2 values)").arg(text).arg(count)
    }
    signal methodWindowRequested()
    signal deviceFolderRequested()
    // The Device menu is opening: the host says whether anything was downloaded.
    signal deviceMenuOpening()
    property bool downloadsExist: false
    signal aboutRequested()
    // File > Recent projects: RecentProjects' entries, newest first.
    property QtObject recentProjects: null
    signal recentProjectRequested(string path)
    // File › Open file…: a downloaded file, or any, in the Viewer.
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
        MenuItem { objectName: "menuNewProject"; action: bar.commands.newProjectAction }
        MenuItem { objectName: "menuOpenProject"; action: bar.commands.openProjectAction }
        Menu {
            id: recentMenu
            objectName: "menuRecentProjects"
            title: qsTr("&Recent projects")
            enabled: bar.commands.openProjectAction.enabled
            // Asked again each time: a drive may have come or gone.
            onAboutToShow: if (bar.recentProjects) bar.recentProjects.check()
            Instantiator {
                model: bar.recentProjects ? bar.recentProjects.entries : []
                delegate: MenuItem {
                    required property var modelData
                    required property int index
                    objectName: "menuRecentProject_" + index
                    text: (modelData.found === false ? qsTr("%1 — Not found · %2") : qsTr("%1 — %2"))
                              .arg(bar.commands.literal(modelData.name)).arg(bar.commands.literal(modelData.folder))
                    onTriggered: bar.recentProjectRequested(modelData.path)
                }
                onObjectAdded: function(index, object) { recentMenu.insertItem(index, object) }
                onObjectRemoved: function(index, object) { recentMenu.removeItem(object) }
            }
            MenuSeparator {}
            MenuItem {
                objectName: "menuClearRecentProjects"
                text: qsTr("&Clear the list")
                enabled: !!bar.recentProjects && bar.recentProjects.entries.length > 0
                onTriggered: bar.recentProjects.clear()
            }
        }
        MenuItem { objectName: "menuSaveProject"; action: bar.commands.saveProjectAction }
        MenuItem { objectName: "menuSaveProjectAs"; action: bar.commands.saveProjectAsAction }
        MenuItem { objectName: "menuProjectSettings"; action: bar.commands.projectSettingsAction }
        MenuItem { objectName: "menuClearRecordings"; action: bar.commands.clearRecordingsAction }
        MenuItem { objectName: "menuCloseProject"; action: bar.commands.closeProjectAction }
        MenuSeparator {}
        MenuItem {
            objectName: "menuConnect"
            action: bar.commands.connectAction
        }
        MenuItem { objectName: "menuDisconnect"; action: bar.commands.disconnectAction }
        MenuSeparator {}
        MenuItem {
            objectName: "menuOpenFile"
            action: bar.commands.openFileAction
        }
        MenuItem {
            objectName: "menuSave"
            // Every file in the Viewer is the project's; a device's file is
            // saved to its copy there, never on the device.
            text: qsTr("&Save on this computer\tCtrl+S")
            enabled: !!bar.viewerContent && bar.viewerContent.modified && !bar.writing
            onTriggered: bar.viewer.save()
        }
        MenuItem {
            objectName: "menuWriteToDevice"
            text: bar.writesCopy ? qsTr("&Write your copy to the device…") : qsTr("&Write to the device…")
            visible: !!bar.viewerContent && bar.viewerContent.devicePath.length > 0 && bar.writeWhose !== "device"
            height: visible ? implicitHeight : 0
            enabled: !bar.writing && bar.writeBlocked.length === 0
            onTriggered: bar.writeRequested()
        }
        MenuItem {
            objectName: "menuSaveAs"
            // What the tab shows, edits not saved included.
            text: qsTr("Save a cop&y as…\tCtrl+Shift+S")
            enabled: bar.viewerReady
            onTriggered: bar.viewer.saveCopy()
        }
        MenuItem {
            objectName: "menuReload"
            // The device's file read into the project's copy again.
            text: !!bar.viewerContent && bar.viewerContent.devicePath.length > 0 && !bar.viewer.reloadable
                  ? qsTr("&Read again from the device (not connected)\tCtrl+R")
                  : qsTr("&Read again from the device\tCtrl+R")
            visible: !bar.viewerContent || bar.viewerContent.devicePath.length > 0
            height: visible ? implicitHeight : 0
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
            objectName: "menuUndo"
            // A step that waits keeps its name, greyed.
            text: bar.router.undoText.length > 0 ? qsTr("&Undo: %1\tCtrl+Z").arg(bar.commands.literal(bar.router.undoText))
                                                 : qsTr("&Undo\tCtrl+Z")
            enabled: bar.router.canUndo
            onTriggered: bar.router.undo()
        }
        MenuItem {
            objectName: "menuRedo"
            text: bar.router.redoText.length > 0 ? qsTr("&Redo: %1\tCtrl+Y").arg(bar.commands.literal(bar.router.redoText))
                                                 : qsTr("&Redo\tCtrl+Y")
            enabled: bar.router.canRedo
            onTriggered: bar.router.redo()
        }
        MenuSeparator {}
        // The file in front: its view's Find, Go to in Hex and Text.
        MenuItem {
            objectName: "menuFind"
            text: qsTr("&Find…\tCtrl+F")
            enabled: !!bar.viewer && bar.viewer.findable
            onTriggered: bar.viewer.openFind()
        }
        MenuItem {
            objectName: "menuGoTo"
            text: qsTr("&Go to…\tCtrl+G")
            enabled: !!bar.viewer && bar.viewer.goable
            onTriggered: bar.viewer.openGoTo()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuPaste"
            text: bar.viewerReadOnly.length > 0 ? qsTr("&Paste over the bytes (read-only)\tCtrl+V")
                                                : qsTr("&Paste over the bytes\tCtrl+V")
            enabled: !!bar.viewerContent && bar.viewerContent.editing && !bar.writing
            onTriggered: bar.viewer.paste()
        }
        MenuItem {
            objectName: "menuReplace"
            text: bar.viewerReadOnly.length > 0 ? qsTr("Repl&ace… (read-only)\tCtrl+H") : qsTr("Repl&ace…\tCtrl+H")
            enabled: !!bar.viewerContent && bar.viewerContent.editing && !bar.writing
            onTriggered: bar.viewer.openReplace()
        }
        // Edits not saved and bytes other than the device's, one run after
        // another, in Hex.
        MenuItem {
            objectName: "menuNextDifference"
            text: qsTr("&Next difference\tF8")
            enabled: !!bar.viewer && bar.viewer.differences
            onTriggered: bar.viewer.nextDifference(true)
        }
        MenuItem {
            objectName: "menuPreviousDifference"
            text: qsTr("Prev&ious difference\tShift+F8")
            enabled: !!bar.viewer && bar.viewer.differences
            onTriggered: bar.viewer.nextDifference(false)
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuEditBytes"
            text: bar.viewerContent && bar.viewerContent.editing ? qsTr("S&top editing the bytes")
                : bar.viewerReadOnly.length > 0 ? qsTr("&Edit the bytes (read-only)") : qsTr("&Edit the bytes")
            enabled: !!bar.viewerContent && bar.viewerContent.loaded && bar.viewerContent.size > 0 && !bar.writing
                     && bar.viewerReadOnly.length === 0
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
        onAboutToShow: ++bar.viewOpened
        Repeater {
            model: bar.panels
            delegate: MenuItem {
                required property var modelData
                objectName: "viewPanel_" + modelData.key
                text: bar.panelText(modelData)
                checkable: true
                checked: modelData.dock.isOpen
                onTriggered: bar.panelToggled(modelData.dock, this)
            }
        }
        MenuItem { objectName: "menuNewPlot"; action: bar.commands.newPlotAction }
        Menu {
            title: qsTr("&Advanced")
            Repeater {
                model: bar.advancedPanels
                delegate: MenuItem {
                    required property var modelData
                    objectName: "viewPanel_" + modelData.key
                    text: bar.panelText(modelData)
                    checkable: true
                    checked: modelData.dock.isOpen
                    onTriggered: bar.panelToggled(modelData.dock, this)
                }
            }
        }
        MenuSeparator {}
        Menu {
            title: qsTr("&Perspectives")
            exclusive: true
            MenuItem { objectName: "perspective_measure"; action: bar.commands.measureAction }
            MenuItem { objectName: "perspective_files"; action: bar.commands.filesAction }
            MenuItem { objectName: "perspective_diagnose"; action: bar.commands.diagnoseAction }
        }
        MenuItem { objectName: "menuCommandPalette"; action: bar.paletteAction }
        MenuItem { objectName: "menuFindEndpoint"; action: bar.commands.findAction }
        MenuItem { objectName: "menuResetLayout"; action: bar.commands.resetLayoutAction }
        Menu {
            title: qsTr("&Zoom")
            MenuItem {
                objectName: "menuZoomIn"
                action: bar.commands.zoomInAction
            }
            MenuItem {
                objectName: "menuZoomOut"
                action: bar.commands.zoomOutAction
            }
            MenuItem {
                objectName: "menuResetZoom"
                action: bar.commands.resetZoomAction
            }
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuProtocolTerms"
            action: bar.commands.protocolTermsAction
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
            objectName: "menuReadWatch"
            action: bar.commands.readWatchAction
        }
        MenuItem {
            objectName: "menuPollWatch"
            action: bar.commands.pollWatchAction
        }
        MenuSeparator {}
        MenuItem {
            objectName: "menuAllowChanges"
            action: bar.commands.allowChangesAction
        }
        // A device that keeps its name must let itself be renamed, and changes be
        // allowed; a name for one that keeps none stays here and changes nothing
        // of it. A name belongs to an ID: without one there is none.
        MenuItem {
            objectName: "renameDeviceItem"
            readonly property bool there: bar.session.ready || bar.session.filesOnly
            text: there && bar.session.identityState !== Client.ConnectionSession.Reading && bar.session.deviceId.length === 0
                  ? qsTr("Re&name the device… (it does not say which one it is)") : qsTr("Re&name the device…")
            enabled: bar.naming.here || (bar.session.renamable && bar.session.keepsName && bar.provider.details.allowMutations)
            onTriggered: bar.renameRequested()
        }
        // The device's Modbus map, saved for whoever configures the SCADA
        // (MB-1c); the program itself never speaks Modbus.
        MenuItem {
            objectName: "exportModbusItem"
            readonly property bool live: bar.session.ready
            readonly property bool known: live ? bar.provider.modbusMap.state === "known"
                                               : !!bar.keptModbus && bar.keptModbus.state === "known"
            text: live && known ? qsTr("Export &Modbus Map…")
                : known ? qsTr("Export &Modbus Map of %1…").arg(bar.commands.literal(bar.keptModbus.words))
                : live ? qsTr("Export &Modbus Map (the device publishes none)")
                : qsTr("Export &Modbus Map (none kept in the project)")
            enabled: known
            onTriggered: bar.exportModbusRequested()
        }
        MenuSeparator {}
        MenuItem { objectName: "menuOwnProgram"; action: bar.commands.ownProgramAction }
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
