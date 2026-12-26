// The Files dock (DS-2c): its own file; the window it belongs to is host.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias explorer: filesExplorer
    uniqueName: "telemetry.files"
    title: dock.host.views.titleFor("files")
    FilesExplorer {
        id: filesExplorer
        property var kddockwidgets_min_size: Qt.size(300, 220)
        anchors.fill: parent
        project: dock.host.activeProject
        projectFiles: dock.host.localProjectFiles
        deviceFiles: dock.host.remoteFiles
        transfers: dock.host.transfersModel
        importer: projectImport
        deviceName: dock.host.deviceTitle
        newProjectAction: dock.host.actions.newProjectAction
        openProjectAction: dock.host.actions.openProjectAction
        settingsProjectAction: dock.host.actions.projectSettingsAction
        recentProjects: dock.host.recentList
        onRecentProjectRequested: function(path) { dock.host.openRecent(path) }
        onDownloadRequested: function(selection) { dock.host.downloadFiles(selection) }
        onOpenRequested: function(file) { dock.host.openDeviceFile(file) }
        onOpenWithRequested: function(file, view) { dock.host.openDeviceFileAs(file, view) }
        onLocalFileRequested: function(localFile) { dock.host.openLocalFile(localFile) }
        // Without a file it was the connected device's own.
        onProgramRequested: function(localFile) { dock.host.showOwnProgram(localFile, localFile.length === 0) }
        onShowInFolderRequested: function(localPath) {
            if (localPath === project.rootPath)
                Qt.openUrlExternally(fileTransfers.urlOfLocalFile(localPath))
            else dock.host.showInFolder(localPath)
        }
    }
}
