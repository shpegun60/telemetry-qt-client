// Project-owned local files. The host owns the project, storage and Viewer. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import QtQml.Models
import Telemetry.UX

FocusScope {
    id: panel
    objectName: "projectExplorer"
    required property QtObject project
    required property var projectFiles
    property QtObject importer: null
    property Action newProjectAction
    property Action openProjectAction
    property Action settingsProjectAction
    property QtObject recentProjects: null
    signal recentProjectRequested(string path)
    signal localFileRequested(string localFile)
    signal showInFolderRequested(string localPath)
    signal programRequested(string localFile)
    property int modelRevision: 0
    property var contextIndex: null
    property string contextPath: ""
    property bool contextDirectory: false
    readonly property int entryCount: {
        const revision = modelRevision
        return project.active && projectFiles.ready ? projectFiles.rowCount(projectFiles.rootIndex) : 0
    }

    function activate(row) {
        if (!project.active || !projectFiles.ready || row < 0 || row >= tree.rows)
            return
        const index = tree.modelIndex(Qt.point(0, row))
        if (projectFiles.isDirectory(index)) {
            tree.toggleExpanded(row)
        } else {
            const path = projectFiles.filePathAt(index)
            if (path.length > 0)
                panel.localFileRequested(path)
        }
    }
    function fileIcon(name, directory) {
        if (directory)
            return "folder"
        const suffix = name.toLowerCase().split(".").pop()
        if (["csv", "tsv", "sqlite"].indexOf(suffix) >= 0)
            return "fileTable"
        if (["json", "jsonl"].indexOf(suffix) >= 0)
            return "fileJson"
        if (["txt", "log", "md", "ini", "yaml", "yml", "xml", "conf"].indexOf(suffix) >= 0)
            return "fileText"
        return "file"
    }
    // "12:04", with the date when not today.
    function timeText(when) {
        if (!when || !(when instanceof Date) || isNaN(when.getTime()))
            return ""
        return when.toDateString() === new Date().toDateString()
               ? when.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
               : when.toLocaleString(Qt.locale(), Locale.ShortFormat)
    }
    function checkedContextPath() {
        const revision = modelRevision
        if (!project.active || !projectFiles.ready || !contextIndex || !contextIndex.valid)
            return ""
        const path = projectFiles.pathAt(contextIndex)
        return path === contextPath ? path : ""
    }
    function showMenu(row, anchor, x, y) {
        if (row < 0 || row >= tree.rows)
            return
        const index = tree.modelIndex(Qt.point(0, row))
        const path = projectFiles.pathAt(index)
        if (path.length === 0)
            return
        tree.selectionModel.setCurrentIndex(index, ItemSelectionModel.ClearAndSelect)
        contextIndex = index
        contextPath = path
        contextDirectory = projectFiles.isDirectory(index)
        // Over the tree and not on the row, which may go while it is open.
        const at = anchor.mapToItem(tree, x, y)
        contextMenu.popup(tree, at.x, at.y)
    }
    function clearContext() {
        // Release the borrowed model index before bindings or popup callbacks run.
        contextIndex = null
        contextPath = ""
        contextDirectory = false
        contextMenu.close()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Type.padding
        spacing: Type.spacing
        visible: !panel.project.active
        Label {
            Layout.fillWidth: true
            text: qsTr("Open a project to keep files and recordings.")
            wrapMode: Text.Wrap
            color: Theme.textSecondary
        }
        RecentProjectRows {
            objectName: "projectExplorerRecent"
            Layout.fillWidth: true
            visible: count > 0
            projects: panel.recentProjects
            shown: 3
            onOpenRequested: function(path) { panel.recentProjectRequested(path) }
            onEmptied: explorerNew.forceActiveFocus(Qt.TabFocusReason)
        }
        LinkButton {
            id: explorerNew
            objectName: "projectExplorerNew"
            action: panel.newProjectAction
            text: qsTr("New project…")
            enabled: panel.newProjectAction !== null && panel.newProjectAction.enabled
            tint: Theme.accent
        }
        LinkButton {
            objectName: "projectExplorerOpen"
            action: panel.openProjectAction
            text: qsTr("Open project…")
            enabled: panel.openProjectAction !== null && panel.openProjectAction.enabled
        }
        Item { Layout.fillHeight: true }
    }
    Label {
        anchors.fill: parent
        anchors.margins: Type.padding
        visible: panel.project.active && !(panel.importer && panel.importer.active) &&
                 (!panel.projectFiles.ready || panel.entryCount === 0)
        text: panel.projectFiles.ready ? qsTr("Nothing in the project yet.") : qsTr("Reading project files…")
        wrapMode: Text.Wrap
        color: Theme.textSecondary
    }
    TreeView {
        id: tree
        objectName: "projectFilesTree"
        Accessible.name: qsTr("Project files")
        anchors.fill: parent
        visible: panel.project.active && panel.projectFiles.ready && panel.entryCount > 0
        model: panel.projectFiles
        rootIndex: panel.projectFiles.rootIndex
        selectionModel: ItemSelectionModel { model: tree.model }
        selectionMode: TableView.SingleSelection
        activeFocusOnTab: true
        clip: true
        animate: false
        columnWidthProvider: function() { return Math.max(1, tree.width) }
        onWidthChanged: Qt.callLater(function() { tree.forceLayout() })
        Keys.onReturnPressed: panel.activate(currentRow)
        Keys.onEnterPressed: panel.activate(currentRow)
        // Tab leaves the tree and the arrows move within it, as in any grid;
        // TableView itself would step through every row first (S4-E).
        Keys.onTabPressed: tree.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
        Keys.onBacktabPressed: tree.nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
        Keys.onShortcutOverride: function(event) {
            event.accepted = (event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_R
        }
        Keys.onPressed: function(event) {
            if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_R) {
                panel.projectFiles.refresh()
                event.accepted = true
            } else if (event.key === Qt.Key_Menu ||
                       (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                if (currentRow >= 0) {
                    const item = tree.itemAtCell(Qt.point(0, currentRow))
                    panel.showMenu(currentRow, item || tree, Type.padding, item ? item.height : Type.rowHeight)
                }
                event.accepted = true
            }
        }
        Keys.onRightPressed: function(event) {
            event.accepted = currentRow >= 0 && panel.projectFiles.isDirectory(selectionModel.currentIndex)
            if (event.accepted)
                tree.expand(currentRow)
        }
        Keys.onLeftPressed: function(event) {
            event.accepted = currentRow >= 0 && panel.projectFiles.isDirectory(selectionModel.currentIndex)
            if (event.accepted)
                tree.collapse(currentRow)
        }
        delegate: Basic.TreeViewDelegate {
            id: localRow
            objectName: "projectFileRow"
            readonly property string name: model && typeof model.name === "string" ? model.name : ""
            readonly property bool directory: !!model && model.directory === true
            readonly property string relativePath: model && typeof model.relativePath === "string" ? model.relativePath : ""
            // A device's file saved here differently from its bytes as read (FL-1e).
            readonly property real deviceDiffers: model && typeof model.deviceDiffers === "number" ? model.deviceDiffers : 0
            readonly property var deviceReadAt: model ? model.deviceReadAt : null
            readonly property string differsTip: deviceDiffers <= 0 ? ""
                : deviceDiffers === 1
                  ? qsTr("This copy differs from the device's file as read at %1: 1 byte. Open it to write or restore.").arg(panel.timeText(deviceReadAt))
                  : qsTr("This copy differs from the device's file as read at %1: %L2 bytes. Open it to write or restore.").arg(panel.timeText(deviceReadAt)).arg(deviceDiffers)
            implicitWidth: tree.width
            implicitHeight: Type.rowHeight
            indentation: Type.iconSize + Type.spacing
            leftMargin: Type.padding
            rightPadding: Type.padding
            indicator: TreeChevron { row: localRow }
            text: name
            palette.highlight: tree.activeFocus ? Theme.stateSelected : Theme.stateSelectedInactive
            background: Rectangle {
                color: localRow.highlighted ? localRow.palette.highlight
                     : localRow.hovered ? Theme.stateHover : "transparent"
                border.width: localRow.current && tree.activeFocus ? 2 : 0
                border.color: Theme.focusRing
            }
            contentItem: RowLayout {
                spacing: Type.spacing
                ToolIcon {
                    Layout.preferredWidth: Type.iconSize
                    Layout.preferredHeight: Type.iconSize
                    name: panel.fileIcon(localRow.name, localRow.directory)
                    color: localRow.highlighted && tree.activeFocus ? Theme.selectedForeground : Theme.textSecondary
                }
                Label {
                    id: nameLabel
                    Layout.fillWidth: true
                    text: localRow.name
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    color: localRow.highlighted && tree.activeFocus ? Theme.selectedForeground : Theme.textPrimary
                    // Room for the mark, which stands right after the name.
                    rightPadding: deviceMark.visible ? deviceMark.implicitWidth + Type.tight : 0
                    // A device's file saved here differently from its bytes as read.
                    Label {
                        id: deviceMark
                        objectName: "projectFileDeviceDiffers"
                        visible: localRow.deviceDiffers > 0
                        x: nameLabel.leftPadding + Type.tight
                           + Math.min(nameLabel.implicitWidth - nameLabel.leftPadding - nameLabel.rightPadding,
                                      nameLabel.width - nameLabel.leftPadding - nameLabel.rightPadding)
                        anchors.verticalCenter: parent.verticalCenter
                        text: "\u2260"  // untranslated: a sign, the same in every language
                        color: localRow.highlighted && tree.activeFocus ? Theme.selectedForeground : Theme.info
                    }
                }
            }
            onDoubleClicked: if (!directory) panel.activate(row)
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: function(point) { panel.showMenu(localRow.row, localRow, point.position.x, point.position.y) }
            }
            ToolTip.visible: hovered
            ToolTip.delay: 600
            ToolTip.text: differsTip.length > 0 ? qsTr("%1\n%2").arg(relativePath).arg(differsTip) : relativePath
            Accessible.name: directory ? qsTr("%1, folder").arg(name)
                           : deviceDiffers > 0 ? qsTr("%1, differs from the device's").arg(name) : name
            Accessible.description: differsTip
        }
        ScrollBar.vertical: ScrollBar {}
        Connections {
            target: Type
            function onRowHeightChanged() { Qt.callLater(function() { tree.forceLayout() }) }
        }
    }
    Connections {
        target: panel.projectFiles
        // QModelIndex is borrowed: do not retain it across structural changes.
        function onModelAboutToBeReset() { panel.clearContext() }
        function onLayoutAboutToBeChanged() { panel.clearContext() }
        function onRowsAboutToBeInserted() { panel.clearContext() }
        function onRowsAboutToBeRemoved() { panel.clearContext() }
        function onRowsAboutToBeMoved() { panel.clearContext() }
        function onRowsInserted() { panel.clearContext(); ++panel.modelRevision }
        function onRowsRemoved() { panel.clearContext(); ++panel.modelRevision }
        function onRowsMoved() { panel.clearContext(); ++panel.modelRevision }
        function onModelReset() { panel.clearContext(); ++panel.modelRevision }
        function onLayoutChanged() { panel.clearContext(); ++panel.modelRevision }
        function onChanged() { panel.clearContext(); ++panel.modelRevision }
    }
    Menu {
        id: contextMenu
        objectName: "projectFileMenu"
        MenuItem {
            objectName: "projectFileMenuOpen"
            text: panel.contextDirectory ? qsTr("Expand or collapse folder") : qsTr("&Open")
            enabled: panel.checkedContextPath().length > 0
            font.weight: Type.headingWeight
            onTriggered: {
                const path = panel.checkedContextPath()
                if (path.length === 0)
                    return
                if (panel.contextDirectory) {
                    const row = tree.rowAtIndex(panel.contextIndex)
                    if (row >= 0)
                        tree.toggleExpanded(row)
                } else if (panel.projectFiles.filePathAt(panel.contextIndex) === path) {
                    panel.localFileRequested(path)
                }
            }
        }
        MenuItem {
            objectName: "projectFileMenuProgram"
            // What a device says of itself: a program of one's own is made from it.
            visible: !panel.contextDirectory && panel.checkedContextPath().endsWith("/descriptor.bin")
            height: visible ? implicitHeight : 0
            text: qsTr("Your own &Qt program…")
            onTriggered: panel.programRequested(panel.checkedContextPath())
        }
        MenuItem {
            objectName: "projectFileMenuCopyPath"
            text: qsTr("Copy &path")
            enabled: panel.checkedContextPath().length > 0
            onTriggered: {
                const path = panel.checkedContextPath()
                if (path.length > 0)
                    Clipboard.setText(path)
            }
        }
        MenuItem {
            objectName: "projectFileMenuReveal"
            text: qsTr("Show in &folder")
            enabled: panel.checkedContextPath().length > 0
            onTriggered: {
                const path = panel.checkedContextPath()
                if (path.length > 0)
                    panel.showInFolderRequested(path)
            }
        }
        MenuSeparator {}
        MenuItem {
            objectName: "projectFileMenuSettings"
            action: panel.settingsProjectAction
            text: qsTr("Project settings…")
            enabled: panel.settingsProjectAction !== null && panel.settingsProjectAction.enabled
        }
    }
}
