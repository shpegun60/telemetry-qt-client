// The Viewer dock (DS-2c): its own file; the window it belongs to is host.
// The opened files, one tab each: made on the first Open, a tab beside the
// Plots, where a table has room.
// The keys that act on the tabs stay in the window, Main.qml: declared here
// they would follow the dock into a window of its own when it floats.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    // Writes a tab's copy to the device, or says why it can't be written now.
    required property WriteToDevice writer
    // The question before a tab with edits not saved closes.
    required property UnsavedChangesDialog unsavedDialog
    // The tabs, and the files' viewers in the same order.
    readonly property alias tabs: viewerTabs
    readonly property alias pages: viewerPages
    uniqueName: "telemetry.viewer"
    title: dock.host.views.titleFor("viewer")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(360, 240)
        anchors.fill: parent
        color: Theme.surfaceWindow
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            visible: openFiles.count > 0
            TabBar {
                id: viewerTabs
                objectName: "viewerTabs"
                Layout.fillWidth: true
                // Scrolled tabs stay inside the Viewer, never over its neighbours.
                clip: true
                Repeater {
                    id: viewerTabRepeater
                    model: openFiles
                    TabButton {
                        id: viewerTab
                        documentTab: true
                        required property int index
                        required property string name
                        required property string devicePath
                        required property bool loading
                        required property var content
                        // The device's own name, never replaced; two of the
                        // same name carry their folder (OpenFiles). A dot
                        // after it while it has edits not saved.
                        readonly property bool unsaved: !!content && content.modified
                        // It shows the file from before a download (fromBefore).
                        readonly property bool before: !!content && dock.fromBefore[content.localFile] === true
                        // An arrow up while the copy is written to the device.
                        readonly property bool writing: fileTransfers.activeCount >= 0 && !!content
                                                        && fileTransfers.uploading(content.localFile)
                        // The device's version opened after a conflict, told apart from the copy.
                        readonly property var version: !!content ? dock.host.deviceVersions[content.localFile] : undefined
                        readonly property string shownName: version ? version.name : name
                        text: writing ? qsTr("%1 ↑").arg(shownName) : unsaved || before ? qsTr("%1 ●").arg(shownName) : shownName
                        Accessible.name: writing ? qsTr("%1, being written to the device").arg(shownName)
                                       : unsaved ? qsTr("%1, not saved").arg(shownName)
                                       : before ? qsTr("%1, not the file on the disk").arg(shownName) : shownName
                        width: implicitWidth
                        // Two open files of one name: each says its folder, muted.
                        // The device's own file says "device"; a copy here, the
                        // nearest folder where its path and the other's part.
                        readonly property string wholePath: devicePath.length > 0 ? devicePath
                            : (content ? String(content.localFile).replace(/\\/g, "/") : "")
                        suffix: {
                            void openFiles.count
                            let other = null
                            for (let i = 0; i < viewerTabRepeater.count; ++i) {
                                const tab = viewerTabRepeater.itemAt(i)
                                if (tab && tab !== viewerTab && tab.shownName === viewerTab.shownName)
                                    other = tab
                            }
                            if (!other)
                                return ""
                            if (devicePath.length > 0 && other.devicePath.length === 0)
                                return qsTr("device")
                            const mine = wholePath.split("/").filter(function(part) { return part.length > 0 })
                            const theirs = String(other.wholePath).split("/").filter(function(part) { return part.length > 0 })
                            for (let k = 2; k <= mine.length; ++k) {
                                const folder = mine[mine.length - k]
                                if (theirs.length < k || theirs[theirs.length - k] !== folder)
                                    return folder
                            }
                            return devicePath.length > 0 ? qsTr("device") : qsTr("project")
                        }
                        // Room for the tab's × at its end.
                        rightPadding: closeTab.width + 8
                        ToolTip.visible: hovered && devicePath.length > 0 && !closeTab.hovered
                        ToolTip.text: version ? version.tip : devicePath
                        Accessible.description: devicePath
                        // Every tab closes with its ×, as tabs everywhere do;
                        // it shows on the current tab and under the pointer.
                        ToolButton {
                            id: closeTab
                            objectName: "viewerTabClose"
                            anchors.right: parent.right
                            anchors.rightMargin: Type.tight
                            anchors.verticalCenter: parent.verticalCenter
                            implicitWidth: Math.round(Type.controlHeight * 0.75)
                            implicitHeight: Math.round(Type.controlHeight * 0.75)
                            flat: true
                            focusPolicy: Qt.NoFocus
                            opacity: viewerTab.checked || viewerTab.hovered || hovered ? 1 : 0
                            text: qsTr("×")
                            Accessible.name: qsTr("Close %1").arg(viewerTab.name)
                            onClicked: dock.closeViewerTab(viewerTab.index)
                        }
                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: function(point) {
                                viewerTabs.currentIndex = viewerTab.index
                                tabMenu.openOn(viewerTab, point.position.x, point.position.y)
                            }
                        }
                        // The same menu from the keyboard: the Menu key or Shift+F10.
                        Keys.onPressed: function(event) {
                            if (event.key === Qt.Key_Menu
                                    || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                                tabMenu.openOn(viewerTab, 0, viewerTab.height)
                                event.accepted = true
                            }
                        }
                        // While the file is read: a line along the tab's edge.
                        Rectangle {
                            visible: viewerTab.loading
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 2
                            color: Theme.info
                        }
                        TapHandler {
                            acceptedButtons: Qt.MiddleButton
                            onTapped: dock.closeViewerTab(viewerTab.index)
                        }
                    }
                }
            }
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: viewerTabs.currentIndex
                Repeater {
                    id: viewerPages
                    model: openFiles
                    // Its `content` comes from the OpenFiles row of the same name.
                    FileViewer {
                        id: page
                        required property int index
                        // Editing's actions are on the window's toolbar, the
                        // file's in its tab's menu (a right click, or the Menu key).
                        editToolsShown: false
                        menuButtonShown: false
                        // Its device is the one connected: a copy of another
                        // device's file is not read again from this one.
                        deviceConnected: deviceFiles.available && dock.host.ofConnectedDevice(content.localFile)
                        reloadable: deviceConnected && content.devicePath.length > 0
                        readOnlyNote: dock.host.readOnlyNote(content)
                        // Its rows lead to the endpoints, greyed with why while its device is away.
                        endpointsShown: !connection.filesOnly
                        onEndpointRequested: function(path, place) { dock.host.showEndpoint(path, place) }
                        onProgramRequested: function(localFile) { dock.host.showOwnProgram(localFile) }
                        onReloadRequested: dock.host.reopenDeviceFile(content.devicePath)
                        // Its own buttons ask by this: the window asks about edits
                        // not saved and about the copy, in one question.
                        function askReload() { reloadRequested() }
                        // Which edits it has that are not saved: a number that grows
                        // with each, 0 for none. As many bytes may be other ones.
                        property int editRevision: 0
                        readonly property int edits: content.modified ? editRevision : 0
                        Connections {
                            target: page.content
                            function onBytesEdited() { ++page.editRevision }
                            // It is on the disk in the place of a download.
                            function onSaved() { dock.setFromBefore(page.content.localFile, false) }
                            function onEditChanged() {
                                if (dock.fromBefore[page.content.localFile] === true) Qt.callLater(dock.readDiscarded)
                            }
                        }
                        onCancelRequested: dock.closeViewerTab(index)
                        onOpenExternallyRequested: function(localFile) {
                            Qt.openUrlExternally(fileTransfers.urlOfLocalFile(localFile))
                        }
                        onShowInFolderRequested: function(localFile) { dock.host.showInFolder(localFile) }
                        onCloseRequested: dock.closeViewerTab(index)
                        // Open with ▸ Another program: once read, handed over.
                        onReadyChanged: if (ready && dock.host.takeExternal(content.localFile))
                            Qt.openUrlExternally(fileTransfers.urlOfLocalFile(content.localFile))
                        // While the copy is written to the device its steps wait (UR-1).
                        Binding {
                            target: content
                            property: "writing"
                            value: fileTransfers.activeCount >= 0 && fileTransfers.uploading(content.localFile)
                        }
                    }
                }
            }
        }
        Label {
            visible: openFiles.count === 0
            anchors.centerIn: parent
            width: parent.width - 32
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: qsTr("Open a device file to see it here.")
        }
    }
    // The files whose tabs show what was there before a download, with edits that
    // were not saved then, by their local paths.
    property var fromBefore: ({})
    function setFromBefore(localFile, on) {
        if ((fromBefore[localFile] === true) === on) return
        const next = Object.assign({}, fromBefore)
        if (on) next[localFile] = true
        else delete next[localFile]
        fromBefore = next
    }
    // Their edits discarded, they are read as they are on the disk. Edits that
    // were undone can be done again: there the file from before stays.
    function readDiscarded() {
        for (const localFile in fromBefore) {
            const viewer = viewerPages.itemAt(openFiles.rowOf(localFile))
            if (viewer && !viewer.content.modified && viewer.content.history.count === 0)
                showDownloaded(viewer)
        }
    }
    // Reads such a file as it is on the disk now; edits not saved go with it.
    function showDownloaded(viewer) {
        setFromBefore(viewer.content.localFile, false)
        viewer.content.reload()
    }
    function showViewerTab(row) {
        viewerTabs.currentIndex = row
        dock.host.showDock(dock)
        // The keyboard goes where the file is.
        Qt.callLater(function() {
            const viewer = viewerPages.itemAt(row)
            if (viewer)
                viewer.focusContent()
        })
    }
    // Closes tabs; those with edits not saved are asked about first, all in
    // one question, and the rest close only once it is answered.
    function closeViewerTabs(rows) {
        // Kept by their local copies, never by the content objects: a tab may
        // go while the question is open.
        const files = rows.filter(function(row) { return row >= 0 && row < openFiles.count })
                          .map(function(row) { return viewerPages.itemAt(row) })
                          .filter(function(viewer) { return !!viewer })
                          .map(function(viewer) { return viewer.content.localFile })
        const contentOf = function(localFile) {
            const viewer = viewerPages.itemAt(openFiles.rowOf(localFile))
            return viewer ? viewer.content : null
        }
        const edited = files.filter(function(localFile) {
            const content = contentOf(localFile)
            return !!content && content.modified
        })
        const names = edited.map(function(localFile) {
            const content = contentOf(localFile)
            const path = content.devicePath.length > 0 ? content.devicePath : content.localFile
            return path.substring(path.lastIndexOf("/") + 1)
        })
        dock.unsavedDialog.ask(names, function() {
            // Only what is still edited: a second Save after a failure writes nothing twice.
            for (const localFile of edited) {
                const content = contentOf(localFile)
                if (!content || !content.modified)
                    continue
                const problem = content.save()
                if (problem.length > 0)
                    return problem
            }
            return ""
        }, function() {
            for (const localFile of edited) {
                const content = contentOf(localFile)
                if (content)
                    content.discard()
            }
        }, function() {
            // Rows move as tabs close: each file is found again by its copy.
            for (const localFile of files) {
                const row = openFiles.rowOf(localFile)
                if (row < 0)
                    continue
                fileTransfers.cancelFor(localFile)
                // Handing it to another program goes with its tab: a later Open is one here.
                dock.host.takeExternal(localFile)
                openFiles.close(row)
                dock.setFromBefore(localFile, false)
            }
        })
    }
    function closeViewerTab(row) {
        closeViewerTabs([row])
    }
    // The tab menu's closes: every other tab, those to the right, all.
    function closeOtherViewerTabs(row) {
        const rows = []
        for (let i = 0; i < openFiles.count; ++i)
            if (i !== row)
                rows.push(i)
        closeViewerTabs(rows)
    }
    function closeViewerTabsRightOf(row) {
        const rows = []
        for (let i = row + 1; i < openFiles.count; ++i)
            rows.push(i)
        closeViewerTabs(rows)
    }
    function closeAllViewerTabs() {
        const rows = []
        for (let i = 0; i < openFiles.count; ++i)
            rows.push(i)
        closeViewerTabs(rows)
    }
    function currentViewer() {
        // count read here so a binding calling this follows the pages too.
        return openFiles.count > 0 && viewerPages.count > 0 ? viewerPages.itemAt(viewerTabs.currentIndex) : null
    }
    // Its row is a number, another file's once a tab before it goes.
    Connections {
        target: openFiles
        function onRowsAboutToBeRemoved() { tabMenu.close() }
        function onCountChanged() { if (openFiles.count === 0) dock.fromBefore = ({}) }
    }
    // A Viewer tab's menu: the closes first, as in an editor, then the file.
    Menu {
        id: tabMenu
        objectName: "viewerTabMenu"
        property int row: -1
        // It stands over the row of tabs and not on one: an item that goes
        // under an open menu takes the window's shortcuts with it, and left
        // the next opening a parent that was gone.
        function openOn(tab, x, y) {
            const at = tab.mapToItem(viewerTabs, x, y)
            row = tab.index
            popup(viewerTabs, at.x, at.y)
        }
        readonly property var viewer: row >= 0 && row < openFiles.count ? viewerPages.itemAt(row) : null
        MenuItem {
            objectName: "viewerTabMenuClose"
            text: qsTr("&Close\tCtrl+W")
            onTriggered: dock.closeViewerTab(tabMenu.row)
        }
        MenuItem {
            objectName: "viewerTabMenuCloseOthers"
            text: qsTr("Close &others") + (openFiles.count > 1 ? "" : qsTr(" (only one tab)"))
            enabled: openFiles.count > 1
            onTriggered: dock.closeOtherViewerTabs(tabMenu.row)
        }
        MenuItem {
            objectName: "viewerTabMenuCloseRight"
            text: qsTr("Close tabs to the righ&t") + (tabMenu.row < openFiles.count - 1 ? "" : qsTr(" (none to the right)"))
            enabled: tabMenu.row < openFiles.count - 1
            onTriggered: dock.closeViewerTabsRightOf(tabMenu.row)
        }
        MenuItem {
            objectName: "viewerTabMenuCloseAll"
            text: qsTr("Close &all\tCtrl+Shift+W")
            onTriggered: dock.closeAllViewerTabs()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "viewerTabMenuReload"
            // A device's file only: a file of the project alone has no device to read.
            visible: !!tabMenu.viewer && tabMenu.viewer.content.devicePath.length > 0
            height: visible ? implicitHeight : 0
            text: qsTr("&Read again from the device%1\tCtrl+R").arg(tabMenu.viewer && tabMenu.viewer.reloadable ? "" : qsTr(" (not connected)"))
            enabled: !!tabMenu.viewer && tabMenu.viewer.reloadable && !dock.host.uploading(tabMenu.viewer)
            onTriggered: tabMenu.viewer.askReload()
        }
        MenuItem {
            objectName: "viewerTabMenuProgram"
            // The view's own button is there only where it has room.
            visible: !!tabMenu.viewer && tabMenu.viewer.ready && !!tabMenu.viewer.content.decoded && tabMenu.viewer.content.codecName === "Descriptor" // untranslated: a codec's name
            height: visible ? implicitHeight : 0
            text: qsTr("Your own &Qt program…")
            onTriggered: dock.host.showOwnProgram(tabMenu.viewer.content.localFile)
        }
        MenuSeparator {}
        // The edits' actions, while there are edits.
        MenuItem {
            objectName: "viewerTabMenuWrite"
            visible: !!tabMenu.viewer && tabMenu.viewer.content.devicePath.length > 0
            height: visible ? implicitHeight : 0
            text: qsTr("&Write to the device…")
            enabled: !!tabMenu.viewer && !dock.host.uploading(tabMenu.viewer)
                     && dock.writer.blocked(tabMenu.viewer).length === 0
            onTriggered: dock.writer.ask(tabMenu.viewer)
        }
        MenuItem {
            objectName: "viewerTabMenuRestore"
            visible: !!tabMenu.viewer && tabMenu.viewer.restorable
            height: visible ? implicitHeight : 0
            enabled: !dock.host.uploading(tabMenu.viewer)
            text: qsTr("Restore the &device's version…")
            onTriggered: tabMenu.viewer.askRestore()
        }
        MenuItem {
            objectName: "viewerTabMenuDiscard"
            // Undone to the last, there is nothing to discard but the file from before.
            readonly property bool before: !!tabMenu.viewer && !tabMenu.viewer.content.modified
                                           && dock.fromBefore[tabMenu.viewer.content.localFile] === true
            visible: !!tabMenu.viewer && (tabMenu.viewer.content.modified || before)
            height: visible ? implicitHeight : 0
            enabled: !dock.host.uploading(tabMenu.viewer)
            text: before ? qsTr("Show the &downloaded file") : qsTr("&Discard the changes…")
            onTriggered: before ? dock.showDownloaded(tabMenu.viewer) : tabMenu.viewer.askDiscard()
        }
        MenuItem {
            objectName: "viewerTabMenuSaveAs"
            // What the tab shows, edits not saved included.
            text: qsTr("Save a cop&y as…\tCtrl+Shift+S")
            enabled: !!tabMenu.viewer && tabMenu.viewer.ready
            onTriggered: tabMenu.viewer.saveCopy()
        }
        MenuItem {
            objectName: "viewerTabMenuCopyPath"
            text: qsTr("Copy &path\tAlt+Shift+C")
            enabled: !!tabMenu.viewer
            onTriggered: Clipboard.setText(tabMenu.viewer.shownPath)
        }
        MenuItem {
            objectName: "viewerTabMenuCopyLocalPath"
            text: qsTr("Copy &local path")
            enabled: !!tabMenu.viewer
            onTriggered: Clipboard.setText(tabMenu.viewer.content.localFile)
        }
        MenuItem {
            objectName: "viewerTabMenuShow"
            text: qsTr("Show in &folder\tAlt+Shift+R")
            enabled: !!tabMenu.viewer && tabMenu.viewer.ready
            onTriggered: dock.host.showInFolder(tabMenu.viewer.content.localFile)
        }
        MenuItem {
            objectName: "viewerTabMenuExternal"
            text: qsTr("Open in another pro&gram")
            enabled: !!tabMenu.viewer && tabMenu.viewer.ready
            onTriggered: Qt.openUrlExternally(fileTransfers.urlOfLocalFile(tabMenu.viewer.content.localFile))
        }
    }
}
