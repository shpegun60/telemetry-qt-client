// One Files dock, two independent sources; no session or storage ownership. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import Telemetry.UX

Rectangle {
    id: explorer
    objectName: "filesExplorer"
    required property QtObject project
    required property var projectFiles
    required property var deviceFiles
    required property var transfers
    property QtObject importer: null
    readonly property bool importing: importer !== null && importer.active
    property string deviceName: ""
    property Action newProjectAction
    property Action openProjectAction
    property Action settingsProjectAction
    // RecentProjects, shown while no project is open.
    property QtObject recentProjects: null
    signal recentProjectRequested(string path)
    property real projectFraction: 0.5
    signal localFileRequested(string localFile)
    signal downloadRequested(var selection)
    signal openRequested(var file)
    signal openWithRequested(var file, string view)
    signal showInFolderRequested(string localPath)
    // A program of one's own from the device's descriptor.bin; empty for the connected device's own.
    signal programRequested(string localFile)
    color: Theme.surfaceWindow

    function fileName(path) {
        return String(path).substring(String(path).lastIndexOf("/") + 1)
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).split("/").join("\\") : String(path)
    }
    function applyProportion() {
        if (!sections.resizing && projectSection.expanded && deviceSection.expanded && sections.height > 0)
            projectSection.SplitView.preferredHeight = projectFraction * sections.height
    }
    function state() {
        return { projectExpanded: projectSection.expanded, deviceExpanded: deviceSection.expanded,
                 projectFraction: projectFraction }
    }
    function restoreState(value) {
        const saved = value && typeof value === "object" ? value : {}
        projectSection.expanded = typeof saved.projectExpanded === "boolean" ? saved.projectExpanded : true
        deviceSection.expanded = typeof saved.deviceExpanded === "boolean" ? saved.deviceExpanded : deviceFiles.available
        projectFraction = typeof saved.projectFraction === "number" && Number.isFinite(saved.projectFraction)
                          && saved.projectFraction > 0 && saved.projectFraction < 1 ? saved.projectFraction : 0.5
        Qt.callLater(explorer.applyProportion)
    }

    Basic.SplitView {
        id: sections
        objectName: "filesExplorerSections"
        anchors.fill: parent
        orientation: Qt.Vertical
        handle: Rectangle {
            implicitHeight: Type.tight
            color: SplitHandle.pressed ? Theme.accent : SplitHandle.hovered ? Theme.outline : Theme.outlineVariant
        }
        onHeightChanged: explorer.applyProportion()
        onResizingChanged: if (!resizing && projectSection.expanded && deviceSection.expanded)
            explorer.projectFraction = projectSection.height / Math.max(1, projectSection.height + deviceSection.height)
        ExplorerSection {
            id: projectSection
            objectName: "projectFilesSection"
            title: qsTr("Project")
            subtitle: explorer.importing ? qsTr("Importing… %1%").arg(Math.round(explorer.importer.progress * 100))
                     : explorer.project.active ? explorer.project.name : ""
            subtitleTip: explorer.project.active ? qsTr("%1 in %2").arg(explorer.fileName(explorer.project.file))
                                                       .arg(explorer.nativePath(explorer.project.rootPath)) : ""
            countText: explorer.project.active ? String(projectTree.entryCount) : ""
            SplitView.minimumHeight: expanded ? headerHeight + 3 * Type.rowHeight : headerHeight
            SplitView.maximumHeight: expanded ? Infinity : headerHeight
            SplitView.fillHeight: expanded && !deviceSection.expanded
            SplitView.preferredHeight: sections.height * explorer.projectFraction
            onExpandedChanged: Qt.callLater(explorer.applyProportion)
            working: explorer.importing
            progress: explorer.importer ? explorer.importer.progress : -1
            headerActions: [
                LinkButton {
                    objectName: "projectImportCancel"
                    visible: explorer.importing
                    height: Type.rowHeight
                    text: qsTr("Cancel")
                    Accessible.name: qsTr("Cancel the file import")
                    onClicked: if (explorer.importer) explorer.importer.cancel()
                },
                IconToolButton {
                    objectName: "projectFilesSettings"
                    visible: !explorer.importing
                    height: Type.rowHeight
                    implicitWidth: Type.rowHeight
                    iconName: "edit"
                    action: explorer.settingsProjectAction
                    text: qsTr("Project settings…")
                    enabled: explorer.settingsProjectAction !== null && explorer.settingsProjectAction.enabled
                    disabledReason: explorer.project.active ? qsTr("stop polling and wait for file transfers first")
                                                            : qsTr("no project open")
                },
                IconToolButton {
                    objectName: "projectFilesReveal"
                    visible: !explorer.importing
                    height: Type.rowHeight
                    implicitWidth: Type.rowHeight
                    iconName: "folder"
                    text: qsTr("Show the project file in its folder")
                    enabled: explorer.project.active
                    disabledReason: qsTr("no project open")
                    onClicked: explorer.showInFolderRequested(explorer.project.file)
                },
                IconToolButton {
                    objectName: "projectFilesRefresh"
                    visible: !explorer.importing
                    height: Type.rowHeight
                    implicitWidth: Type.rowHeight
                    iconName: "refresh"
                    text: qsTr("Refresh project files")
                    enabled: explorer.project.active
                    disabledReason: qsTr("no project open")
                    onClicked: explorer.projectFiles.refresh()
                }
            ]
            ProjectExplorer {
                id: projectTree
                anchors.fill: parent
                project: explorer.project
                projectFiles: explorer.projectFiles
                importer: explorer.importer
                newProjectAction: explorer.newProjectAction
                openProjectAction: explorer.openProjectAction
                settingsProjectAction: explorer.settingsProjectAction
                recentProjects: explorer.recentProjects
                onRecentProjectRequested: function(path) { explorer.recentProjectRequested(path) }
                onLocalFileRequested: function(localFile) { explorer.localFileRequested(localFile) }
                onShowInFolderRequested: function(localPath) { explorer.showInFolderRequested(localPath) }
                onProgramRequested: function(localFile) { explorer.programRequested(localFile) }
            }
        }
        ExplorerSection {
            id: deviceSection
            objectName: "deviceFilesSection"
            title: qsTr("Device")
            subtitle: explorer.deviceFiles.available ? explorer.deviceName : qsTr("Not connected")
            countText: explorer.deviceFiles.available ? String(explorer.deviceFiles.fileCount) : ""
            SplitView.minimumHeight: expanded ? headerHeight + 3 * Type.rowHeight : headerHeight
            SplitView.maximumHeight: expanded ? Infinity : headerHeight
            SplitView.fillHeight: expanded
            onExpandedChanged: Qt.callLater(explorer.applyProportion)
            headerActions: [
                IconToolButton {
                    objectName: "explorerDeviceDownload"
                    height: Type.rowHeight
                    implicitWidth: Type.rowHeight
                    iconName: "download"
                    text: qsTr("Download the selected device files…")
                    // Why not, first the connection, then the selection, then
                    // the device's own access; empty when it can.
                    readonly property string blocked: {
                        if (!explorer.deviceFiles.available)
                            return qsTr("not connected")
                        if (deviceTree.modelResetting)
                            return qsTr("reading the file list")
                        if (explorer.deviceFiles.selectedCount > 0)
                            return explorer.deviceFiles.selectedReadable > 0 ? ""
                                 : qsTr("the device lets none of these be read")
                        if (!deviceTree.currentIsFile)
                            return qsTr("select a file first")
                        const current = explorer.deviceFiles.fileAt(deviceTree.currentIndex)
                        return !current.sizeKnown || current.readable ? "" : qsTr("not readable")
                    }
                    enabled: blocked.length === 0
                    disabledReason: blocked
                    shortcutText: qsTr("Ctrl+S")
                    onClicked: deviceTree.download()
                },
                IconToolButton {
                    objectName: "explorerDeviceRefresh"
                    height: Type.rowHeight
                    implicitWidth: Type.rowHeight
                    iconName: "refresh"
                    text: qsTr("Refresh the device's file list")
                    enabled: explorer.deviceFiles.available && !explorer.deviceFiles.loading
                    disabledReason: !explorer.deviceFiles.available ? qsTr("not connected")
                                                                    : qsTr("reading the file list")
                    onClicked: explorer.deviceFiles.refresh()
                }
            ]
            DeviceFilesPanel {
                id: deviceTree
                anchors.fill: parent
                files: explorer.deviceFiles
                transfers: explorer.transfers
                headerShown: false
                transfersShown: false
                onDownloadRequested: function(selection) { explorer.downloadRequested(selection) }
                onOpenRequested: function(file) { explorer.openRequested(file) }
                onOpenWithRequested: function(file, view) { explorer.openWithRequested(file, view) }
                onProgramRequested: explorer.programRequested("")
                onShowInFolderRequested: function(localPath) { explorer.showInFolderRequested(localPath) }
            }
        }
    }
    Component.onCompleted: restoreState({})
}
