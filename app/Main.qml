// Telemetry Client window: the header, the menus, and the reusable Telemetry UX
// panels in movable docks. The connection's state and actions live in
// connection/ConnectionController.qml. Design: doc/WINDOW_DESIGN.md. MIT.
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Telemetry
import Telemetry.Client 1.0 as Client
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW
import "connection/Format.js" as Format

ApplicationWindow {
    id: window
    readonly property QtObject activeProject: project
    readonly property QtObject recentList: recentProjects
    readonly property QtObject localProjectFiles: projectFiles
    readonly property QtObject remoteFiles: deviceFiles
    readonly property QtObject transfersModel: fileTransfers
    // The library keeps the copies of the device's files, in the open project (App), reads and saves
    // them, and says what is to be asked first; this window asks, and says how it went.
    readonly property TelemetryFiles files: telemetrySession.files
    width: 1360
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    // Nothing moves while Windows' "Animation effects" is off (DD-1): every
    // panel follows Motion.reduced, read at start and on a settings change.
    readonly property bool reducedMotion: Motion.reduced
    readonly property var extraPlots: [plotDock2, plotDock3, plotDock4, plotDock5]
    // The first of them closed, or null when all are open.
    readonly property var freePlot: {
        for (const dock of extraPlots)
            if (dock && !dock.isOpen)
                return dock
        return null
    }
    // How many values are read now for this Plot alone while it is closed: they
    // are neither in the Watchlist nor on a Plot that is open. It goes on
    // reading so that its curves have no gap when it is opened again.
    function readForClosed(dock) {
        if (dock.isOpen || !dock.plotTraces || !device.watch.active)
            return 0
        const others = [plotDock].concat(extraPlots).filter(other => other.isOpen && other.plotTraces)
                                 .reduce((paths, other) => paths.concat(other.plotTraces.plotted), device.watch.paths())
        return dock.plotTraces.plotted.filter(path => !others.includes(path)).length
    }
    // The Plot that Ctrl+P and the row menus of the Watchlist and the Device tree
    // put values on: the one last in focus, the Plot until another was.
    property var lastPlotTraces: device.plot.traces
    // With lines, the paths a Plot's "+ Value" offered another Plot for, those are on it.
    function newPlot(lines) {
        const dock = freePlot
        if (!dock)
            return false
        // New means empty: its curves from before go (no step).
        if (dock.plotTraces)
            dock.plotTraces.restore(({}))
        plotDock.addDockWidgetAsTab(dock)
        workspaceState.orderTabs()
        dock.setAsCurrentTab()
        lastPlotTraces = dock.plotTraces
        const feed = lines && lines.length > 0 && dock.plotTraces ? device.plot.forPlot(dock.plotTraces) : null
        if (feed)
            feed.addPaths(lines)
        return true
    }
    readonly property string deviceTitle: telemetrySession.shownName.length > 0 ? telemetrySession.shownName : activeText
    readonly property string applicationTitle: project.active ? qsTr("%1 — Telemetry Client").arg(project.name) : qsTr("Telemetry Client")
    // Two windows of two boards with one name are told apart by the sign.
    readonly property string titleDevice: deviceNaming.sign.length > 0 ? deviceTitle + " " + deviceNaming.sign : deviceTitle
    title: connection.filesOnly ? Format.fill(qsTr("%1 (files only) — %2"), titleDevice.length > 0 ? titleDevice : qsTr("Device"), applicationTitle)
         : connection.ready && titleDevice.length > 0 ? Format.fill(qsTr("%1 — %2"), titleDevice, applicationTitle) : applicationTitle
    color: Theme.surfaceWindow
    // The zoom (View > Zoom in, Zoom out, Reset zoom): the window's font, which
    // every control inherits, and the type scale's body, which every size follows.
    font.pointSize: uiZoom.body
    Binding { target: Type; property: "body"; value: uiZoom.body }
    readonly property bool restartLayoutRestored: workspaceState.restored
    readonly property bool layoutReady: workspaceState.ready
    readonly property string currentPerspective: workspaceState.currentKey
    // New/reset layouts show the default table columns without requiring a
    // splitter drag. Saved layouts keep their owner's chosen widths.
    readonly property int defaultTreeWidth: Math.ceil(Type.bodyPixels * 36 + 2 * Type.padding + Type.spacing)
    readonly property int defaultDetailsWidth: Math.ceil(Type.bodyPixels * 30 + 2 * Type.padding)
    palette.window: Theme.surfaceWindow
    palette.windowText: Theme.textPrimary
    palette.base: Theme.surface
    palette.text: Theme.textPrimary
    palette.button: Theme.buttonFill
    palette.buttonText: Theme.textPrimary
    palette.highlight: Theme.stateSelected
    palette.highlightedText: Theme.selectedForeground
    palette.placeholderText: Theme.textMuted
    palette.mid: Theme.outline
    palette.midlight: Theme.buttonFill
    palette.light: Theme.buttonFillPressed
    palette.dark: Theme.surfaceBar
    palette.shadow: Theme.shadow

    ConnectionController {
        id: connectionController
        session: connection
        shownName: telemetrySession.shownName
        naming: deviceNaming
        closer: connectionCloser
        searcher: connectionLook
        deviceWanted: watchRecording.deviceWanted
        history: connectionHistory
        methods: connectionMethods
        initialSelection: startSelection
        connectInitially: connectAtStart
        onLogged: function(text, problem) { window.logEvent(text, problem, qsTr("Connection")) }
        // A method connecting again keeps its window open.
        onReleased: if (!connectionController.reopening && methodWindow.status === Loader.Ready) methodWindow.item.close()
    }

    // What the waiting recording says of its device: that it is looked for, or that somebody has to connect.
    Binding {
        target: watchRecording
        property: "lookingFor"
        value: connectionController.lookingFor
    }

    WorkspaceViews {
        id: workspaceViews
        arrangement: workspaceState
        // name: the panel's title; menuText: the View menu's words, with
        // its mnemonic and, where there is one, its keys.
        entries: [
            { key: "tree", name: qsTr("Device tree"), menuText: qsTr("&Device tree"), dock: treeDock },
            { key: "watch", name: qsTr("Watchlist"), menuText: qsTr("&Watchlist"), dock: watchDock },
            { key: "plot", name: qsTr("Plot"), menuText: qsTr("&Plot"), dock: plotDock },
            { key: "arrays", name: qsTr("Arrays"), menuText: qsTr("Arra&ys"), dock: arraysDock,
              beside: [plotDock, trendDock, viewerDock] },
            { key: "trend", name: qsTr("Trend"), menuText: qsTr("&Trend"), dock: trendDock },
            { key: "details", name: qsTr("Details"), menuText: qsTr("D&etails"), dock: endpointDock },
            { key: "files", name: qsTr("Files"), menuText: qsTr("F&iles"), dock: filesDock },
            { key: "problems", name: qsTr("Problems"), menuText: qsTr("Pro&blems\tCtrl+Shift+M"), dock: problemsDock },
            { key: "transfers", name: qsTr("Transfers"), menuText: qsTr("Tra&nsfers"), dock: transfersDock },
            { key: "log", name: qsTr("Log"), menuText: qsTr("&Log"), dock: logDock },
            { key: "viewer", name: qsTr("Viewer"), menuText: qsTr("&Viewer"), dock: viewerDock },
            { key: "batch", name: qsTr("Batch"), menuText: qsTr("&Batch"), dock: batchDock, advanced: true },
            { key: "plot2", name: qsTr("Plot 2"), menuText: qsTr("Plot &2"), dock: plotDock2, advanced: true },
            { key: "plot3", name: qsTr("Plot 3"), menuText: qsTr("Plot &3"), dock: plotDock3, advanced: true },
            { key: "plot4", name: qsTr("Plot 4"), menuText: qsTr("Plot &4"), dock: plotDock4, advanced: true },
            { key: "plot5", name: qsTr("Plot 5"), menuText: qsTr("Plot &5"), dock: plotDock5, advanced: true }
        ]
    }

    // The window's one Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z (UR-1): it takes a step
    // of the history the keys were last in - a file's in its Viewer, else the
    // workspace's - and says what it did once; the status line shows the words
    // when no panel's notice does.
    UndoRouter {
        id: undoRouter
        objectName: "undoRouter"
        workspace: workspaceHistory
        onAnnounced: function(text, noticed) {
            if (!noticed)
                statusBar.say(text)
        }
    }

    WorkspaceActions {
        id: workspaceActions
        controller: connectionController
        session: connection
        provider: device
        router: undoRouter
        zoom: uiZoom
        protocolTerms: protocolTermsSetting
        newPlotHandler: function() { return window.newPlot() }
        newPlotAvailable: window.freePlot !== null
        layoutReady: window.layoutReady
        workspace: workspaceState
        project: window.activeProject
        projectBusy: window.projectChanging || fileTransfers.activeCount > 0 || projectImport.active || watchRecording.busy
                     || projectRecordings.clearing || projectCopy.active
        recordings: projectRecordings
        watchOperationActive: watchRecording.busy
        watchStartHandler: function(polling) { window.startRecordedWatch(polling) }
        watchStopHandler: function() { window.stopRecordedWatch() }
        onNewProjectRequested: window.chooseProject(true)
        onOpenProjectRequested: window.chooseProject(false)
        onSaveProjectRequested: window.saveProject()
        onSaveProjectAsRequested: window.saveProjectAs()
        onCloseProjectRequested: window.closeProject(false)
        onProjectSettingsRequested: projectSettings.open()
        onClearRecordingsRequested: clearRecordings.ask()
        onOwnProgramRequested: window.showOwnProgram("")
        onPerspectiveRequested: function(key) { window.switchPerspective(key) }
        onOpenFileRequested: window.chooseFileToOpen()
        onFindRequested: window.findEndpoint()
        onProblemsRequested: window.showProblems()
        onResetLayoutRequested: window.resetLayout()
    }

    Action {
        id: commandPaletteAction
        objectName: "commandPaletteAction"
        text: qsTr("Command &palette…")
        shortcut: "Ctrl+Shift+P"
        onTriggered: commandPalette.show()
    }

    CommandPalette {
        id: commandPalette
        commands: workspaceActions
        views: workspaceViews
        hostWindow: window
    }

    CloseWhileSaving {
        id: closeWhileSaving
        recorder: watchRecording
        onStayRequested: window.stayOpen()
        onCloseNowRequested: {
            window.closingAfterRecording = false
            window.closeOver(["recording:" + watchRecording.runId])
        }
    }
    CloseDuringCall {
        id: closeDuringCall
        onStayRequested: window.stayOpen()
        onCloseNowRequested: {
            window.closingAfterCall = false
            window.closeOver([closeDuringCall.call.what])
        }
    }
    ClearRecordings {
        id: clearRecordings
        recordings: projectRecordings
        onFinished: function(text, complete) { window.logEvent(text, !complete, qsTr("History")) }
    }

    EndpointDiscardDialog {
        id: endpointDiscard
        objectName: "endpointDiscardDialog"
        coordinator: endpointSelection
        sourcePanel: treeDock.panel
        hostWindow: window
        panelTitle: workspaceViews.titleFor("details")
    }
    Connections {
        target: endpointSelection
        function onActivated() { window.showDock(endpointDock) }
    }

    header: ToolBar {
        // What the window has to leave it (App.cpp).
        readonly property real leastWidth: headerRow.implicitWidth - connectionChip.implicitWidth + connectionChip.leastWidth + 2 * Type.groupSpacing
        topPadding: Type.tight
        bottomPadding: Type.tight
        background: Rectangle { color: Theme.surfaceBar }
        RowLayout {
            id: headerRow
            anchors.fill: parent
            anchors.leftMargin: Type.groupSpacing
            anchors.rightMargin: Type.groupSpacing
            spacing: Type.padding
            ConnectionSelector {
                id: selector
                controller: connectionController
                Layout.preferredWidth: 300
            }
            HeaderButton {
                id: connectButton
                objectName: "connectButton"
                // While the start card shows a dropped connection, its Reconnect
                // is the one accent on screen.
                primary: !connectionController.linkBusy && !connectionController.looking
                         && !(connectionController.recoveryPending && device.watch.count === 0)
                action: connectionController.linkBusy || connectionController.looking ? workspaceActions.disconnectAction : workspaceActions.connectAction
                text: connectionController.closing ? qsTr("Disconnecting…") : connectionController.looking ? qsTr("Stop looking") : connection.connecting ? qsTr("Cancel") : connection.ready || connection.filesOnly ? qsTr("Disconnect")
                    : connectionController.reconnects ? qsTr("Reconnect") : qsTr("Connect")
                ToolTip.visible: connectionController.recoveryPending && (hovered || visualFocus)
                ToolTip.text: connectionController.recoveryExplanation
            }
            ConnectionChip {
                id: connectionChip
                controller: connectionController
                session: connection
                deviceName: telemetrySession.shownName
                deviceSign: deviceNaming.sign
                panelOpen: selector.panelOpen
                // A long failure or name gives way before the buttons after it do, and before the window.
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                Layout.minimumWidth: Math.min(implicitWidth, leastWidth)
                onDetailsRequested: workspaceActions.problemsAction.trigger()
            }
            PollingChip {
                provider: device
                visible: device.watch.active
                stopHandler: function() { window.stopRecordedWatch() }
            }
            ToolSeparator {}
            // Undo and Redo for the history the keys were last in, then the
            // Viewer's file in front: Edit, Save, Write to the device.
            UndoButtons {
                objectName: "windowUndoButtons"
                router: undoRouter
            }
            FileEditTools {
                objectName: "windowEditTools"
                // Keys brought here by Tab stay with the file in front.
                UndoScope.history: window.frontViewer && window.frontViewer.content
                                   ? window.frontViewer.content.history : null
                viewer: window.frontViewer
                writeBlocked: window.whyNotWrite(window.frontViewer)
                writing: window.uploading(window.frontViewer)
                onWriteRequested: window.writeToDevice()
            }
            Item { Layout.fillWidth: true }
            HeaderButton {
                objectName: "allowChanges"
                action: workspaceActions.allowChangesAction
                text: device.details.allowMutations ? qsTr("Changes allowed · Lock") : qsTr("Read-only")
                tone: device.details.allowMutations ? "warning" : "neutral"
                ToolTip.visible: hovered
                ToolTip.text: device.details.allowMutations ? qsTr("Writes, Commands and Services are allowed. Click to lock.")
                                                    : qsTr("Click to allow writes, Commands and Services on this device.")
            }
        }
    }

    menuBar: AppMenuBar {
        controller: connectionController
        router: undoRouter
        session: connection
        provider: device
        commands: workspaceActions
        naming: deviceNaming
        paletteAction: commandPaletteAction
        viewer: window.frontViewer
        fileCount: openFiles.count
        writeBlocked: window.whyNotWrite(window.frontViewer)
        writeWhose: window.frontViewer ? window.whoseIs(window.frontViewer.content.localFile) : ""
        writing: window.uploading(window.frontViewer)
        onWriteRequested: window.writeToDevice()
        onRenameRequested: renameDevice.open()
        onExportModbusRequested: modbusExport.exportTo("")
        onCloseOthersRequested: window.closeOtherViewerTabs()
        onCloseAllRequested: window.closeAllViewerTabs()
        panels: workspaceViews.panels
        advancedPanels: workspaceViews.advancedPanels
        readForClosed: function(dock) { return window.readForClosed(dock) }
        onPanelToggled: function(dock, item) { window.togglePanel(dock, item) }
        onMethodWindowRequested: window.showMethodWindow()
        onDeviceMenuOpening: {
            downloadsExist = window.downloadsExist()
            // Without a connection, the newest map the project keeps (MB-1c).
            if (!connection.ready)
                deviceModelCopy.findLatest(project.active ? project.rootPath : "")
        }
        keptModbus: deviceModelCopy.map
        onDeviceFolderRequested: window.showDeviceFolder()
        onAboutRequested: about.open()
        onExitRequested: window.close()
        recentProjects: window.recentList
        onRecentProjectRequested: function(path) { window.openRecent(path) }
    }

    footer: StatusBar {
        id: statusBar
        controller: connectionController
        session: connection
        provider: device
        log: eventLog
        transfers: fileTransfers
        zoom: uiZoom
        lasting: watchRecording.held
        recording: watchRecording
        onProblemsRequested: workspaceActions.problemsAction.trigger()
        onTransfersRequested: window.showDock(transfersDock)
    }

    AboutDialog {
        id: about
        anchors.centerIn: parent
    }

    RenameDevice {
        id: renameDevice
        session: connection
        naming: deviceNaming
        allowChanges: device.details.allowMutations
        onCalled: name => {
            const device = connection.deviceName.length > 0 ? Format.fill(qsTr("%1 (%2)"), connection.deviceName, connection.deviceId) : connection.deviceId
            logEvent(name.length > 0 ? Format.fill(qsTr("%1 is called %2 on this computer"), device, name)
                                     : qsTr("%1 has no name of its own on this computer any more").arg(device), false, qsTr("Connection"))
        }
        history: workspaceHistory
        folderAfter: function() {
            const folder = window.deviceFolder()
            const name = folder.substring(folder.lastIndexOf("/") + 1)
            return { name: name, followed: name.length > 0 && name === fileTransfers.deviceFolderName() }
        }
    }

    // Device > Export Modbus Map…: the whole device's map, into the project's
    // folder when a project is open; without a connection, the copy the
    // project keeps.
    ModbusExportDialog {
        id: modbusExport
        objectName: "deviceModbusExport"
        modbusMap: connection.ready ? device.modbusMap : deviceModelCopy.map
        folder: project.active ? fileTransfers.urlOfLocalFile(project.rootPath)
                               : StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
    }

    // Why this connection's copy could not be kept, said once in the Log.
    property string keptModelProblem: ""
    // MB-1c: with a project open, the connected device's descriptor and Modbus
    // map are kept in the project's own folder, so the map exports without
    // the device. Nothing is made or renamed under devices/.
    function keepDeviceModel() {
        if (!project.active || !connection.ready) {
            keptModelProblem = ""
            return
        }
        // Until it has said which one it is, its copy would be called by its address. The map comes after that.
        if (connection.identityState === Client.ConnectionSession.Reading)
            return
        const named = fileTransfers.deviceFolderName()
        const label = connectionController.activeFolderName
        const why = deviceModelCopy.keep(project.rootPath, named.length > 0 ? named : label.length > 0 ? label : qsTr("Unnamed device"))
        // Not the last word while the map is being read: its end, whatever it is, comes here too.
        if (connection.modbusMapState === Client.ConnectionSession.ModbusMapState.Reading)
            return
        if (why.length > 0 && why !== keptModelProblem)
            window.logEvent(qsTr("The device's Modbus map is not kept in the project: %1").arg(why), true, qsTr("Project"))
        keptModelProblem = why
    }
    Connections {
        target: connection
        function onModbusMapChanged() { window.keepDeviceModel() }
    }
    // A project that is opened while the device is there has its map as well, and not only from its next connection on.
    readonly property string rootOfProject: project.active ? project.rootPath : ""
    onRootOfProjectChanged: Qt.callLater(window.keepDeviceModel)

    // Before a copy goes to the device, each time, and after a write that did not end well: the library's own question, as a program of one's own has it.
    // What is asked about a copy to be replaced and about files that are there has its windows here (ReplaceCopyDialog, DownloadQuestions).
    TelemetryFilesQuestion {
        files: window.files
        kinds: ["write"]
    }
    // Every connection begins Read-only, and the person unlocks it: a question that is on the screen says the way, too.
    Binding {
        target: window.files
        property: "writeBlocked"
        value: (connection.ready || connection.filesOnly) && !device.details.allowMutations
               ? qsTr("changes to the device are locked, press Read-only in the header to allow them") : ""
    }
    // Why the viewer's copy cannot go to the device now, for the toolbar and the menu File; "" when it can. First what this window has a way out of, then the library's reason.
    function whyNotWrite(viewer) {
        const content = viewer ? viewer.content : null
        if (!content || content.devicePath.length === 0)
            return ""
        // Which one would be written nobody could tell: it is the copy that is a person's.
        if (whoseIs(content.localFile) === "device")
            return qsTr("This is the device's file: open your copy to write it")
        // The identity changes through the rename.
        if (content.devicePath === "/telemetry/identity.bin" && connection.renamable)
            return qsTr("%1 holds the device's name: use Device › Rename the device…").arg(content.devicePath)
        if (!connection.ready && !connection.filesOnly)
            return qsTr("Connect to write")
        // A copy opened from another device's folder is not this device's.
        if (!viewer.deviceConnected)
            return qsTr("This copy is another device's: connect to it to write")
        if (!content.loaded)
            return qsTr("The copy is not read yet")
        if (!device.details.allowMutations)
            return qsTr("Read-only: press Read-only in the header to allow changes")
        const why = viewerDock.tabs.whyNotWrite
        return why.charAt(0).toUpperCase() + why.substring(1)
    }
    function writeToDevice() {
        if (whyNotWrite(frontViewer).length === 0)
            viewerDock.tabs.write()
    }

    // What the docks in files of their own reach of the window (DS-2c).
    readonly property alias views: workspaceViews
    readonly property alias actions: workspaceActions
    readonly property alias connections: connectionController
    KDDW.DockingArea {
        id: docks
        anchors.fill: parent
        uniqueName: "telemetry-qt-client"
        WatchDock { id: watchDock; host: window }
        TreeDock { id: treeDock; host: window }
        PlotDock { id: plotDock; host: window }
        ExtraPlotDock { id: plotDock2; number: 2; host: window }
        ExtraPlotDock { id: plotDock3; number: 3; host: window }
        ExtraPlotDock { id: plotDock4; number: 4; host: window }
        ExtraPlotDock { id: plotDock5; number: 5; host: window }
        ArraysDock { id: arraysDock; host: window }
        TrendDock { id: trendDock; host: window; watchlistShown: watchDock.isOpen }
        DetailsDock { id: endpointDock; host: window }
        BatchDock { id: batchDock; host: window }
        LogDock { id: logDock; host: window }
        FilesDock { id: filesDock; host: window }
        ProblemsDock { id: problemsDock; host: window }
        TransfersDock { id: transfersDock; host: window }
        ViewerDock { id: viewerDock; host: window }
        // Measure: one Explorer stack, a central Plot/Trend/Viewer, Details on
        // the right and one shared Watchlist/diagnostics strip below them.
        Component.onCompleted: {
            workspaceState.setTabOrder([plotDock].concat(window.extraPlots).map(dock => dock.uniqueName))
            docks.addDockWidget(plotDock, KDDW.KDDockWidgets.Location_OnLeft)
            // Split the work area vertically before adding its right column.
            // The global left insertion then leaves the Explorer full height.
            docks.addDockWidget(watchDock, KDDW.KDDockWidgets.Location_OnBottom, plotDock, Qt.size(700, 240))
            docks.addDockWidget(treeDock, KDDW.KDDockWidgets.Location_OnLeft, null, Qt.size(300, 700))
            docks.addDockWidget(endpointDock, KDDW.KDDockWidgets.Location_OnRight, plotDock, Qt.size(300, 500))
            treeDock.addDockWidgetAsTab(filesDock)
            treeDock.setAsCurrentTab()
            plotDock.addDockWidgetAsTab(arraysDock)
            plotDock.addDockWidgetAsTab(trendDock)
            plotDock.addDockWidgetAsTab(viewerDock)
            for (const extra of window.extraPlots)
                plotDock.addDockWidgetAsTab(extra)
            plotDock.setAsCurrentTab()
            viewerDock.close()
            arraysDock.close()
            for (const extra of window.extraPlots)
                extra.close()
            endpointDock.addDockWidgetAsTab(batchDock)
            // These are tabs of Watchlist, not a second bottom row. Hidden
            // tabs keep their places for explicit View/status activation.
            watchDock.addDockWidgetAsTab(problemsDock)
            watchDock.addDockWidgetAsTab(transfersDock)
            watchDock.addDockWidgetAsTab(logDock)
            endpointDock.setAsCurrentTab()
            batchDock.close()
            logDock.close()
            transfersDock.close()
            problemsDock.close()
            watchDock.setAsCurrentTab()
            Qt.callLater(function() {
                // InitialOption sizes are insertion preferences, not retained
                // splitter widths. Size the final visible groups before capture.
                if (workspaceState.sizeDefaultDock("telemetry.tree", Qt.size(window.defaultTreeWidth, 0), Qt.RightEdge).width <= 0 ||
                    workspaceState.sizeDefaultDock("telemetry.endpoint", Qt.size(window.defaultDetailsWidth, 0), Qt.LeftEdge).width <= 0 ||
                    workspaceState.sizeDefaultDock("telemetry.watch", Qt.size(0, Math.round(docks.height * 0.28)), Qt.TopEdge).height <= 0 ||
                    !workspaceState.saveDefault("measure"))
                    return window.finishDefaults(false)
                // Files: retain the Explorer's left tab group and the
                // central Viewer, with no empty telemetry/bottom regions.
                treeDock.close()
                plotDock.close()
                trendDock.close()
                endpointDock.close()
                watchDock.close()
                window.showDock(filesDock)
                window.showDock(viewerDock)
                if (workspaceState.sizeDefaultDock("telemetry.files", Qt.size(300, 0), Qt.RightEdge).width <= 0 ||
                    !workspaceState.saveDefault("files") || !workspaceState.restoreDefault("measure"))
                    return window.finishDefaults(false)
                // Diagnose: move Watchlist out of Measure's bottom group
                // before positioning Details beside it and history below all.
                plotDock.close()
                trendDock.close()
                filesDock.close()
                docks.addDockWidget(watchDock, KDDW.KDDockWidgets.Location_OnRight, treeDock, Qt.size(700, 500))
                docks.addDockWidget(endpointDock, KDDW.KDDockWidgets.Location_OnRight, watchDock, Qt.size(300, 500))
                docks.addDockWidget(problemsDock, KDDW.KDDockWidgets.Location_OnBottom, null,
                                    Qt.size(docks.width, Math.round(docks.height * 0.30)))
                problemsDock.addDockWidgetAsTab(transfersDock)
                problemsDock.addDockWidgetAsTab(logDock)
                window.showDock(window.problemsModel.count > 0 ? problemsDock : logDock)
                if (workspaceState.sizeDefaultDock("telemetry.tree", Qt.size(window.defaultTreeWidth, 0), Qt.RightEdge).width <= 0 ||
                    workspaceState.sizeDefaultDock("telemetry.endpoint", Qt.size(window.defaultDetailsWidth, 0), Qt.LeftEdge).width <= 0 ||
                    workspaceState.sizeDefaultDock("telemetry.problems", Qt.size(0, Math.round(docks.height * 0.30)), Qt.TopEdge).height <= 0)
                    return window.finishDefaults(false)
                window.finishDefaults(workspaceState.saveDefault("diagnose"))
            })
        }
    }

    // The end of preparing the default arrangements, whether every one was
    // captured or not: the workspace starts either way and a project comes
    // back; one that could not be prepared is a Problem, never a silent stop.
    function finishDefaults(prepared) {
        if (!prepared)
            window.problemsModel.raise("workspace.defaults", 1, qsTr("Workspace"),
                qsTr("The default arrangements could not be prepared, so Reset layout may not bring them back."), "")
        // The project comes back whatever the arrangements did: a project
        // left unrestored would be saved empty over its own state on close.
        if (!workspaceState.initialize() && workspaceState.error.length > 0)
            window.problemsModel.raise("workspace.layout", 1, qsTr("Workspace"), workspaceState.error, "")
        window.showProjectAlone()
        if (project.active)
            window.restoreProject()
    }

    // The connection method's own window, made when first opened.
    Loader { id: methodWindow }
    function showMethodWindow() {
        if (!connectionController.methodWindowOffered)
            return false
        const method = connectionController.activeMethod
        if (methodWindow.status !== Loader.Ready || methodWindow.item.method !== method)
            methodWindow.setSource(method.deviceWindow, { method: method })
        if (methodWindow.status !== Loader.Ready)
            return false
        methodWindow.item.show()
        methodWindow.item.raise()
        methodWindow.item.requestActivate()
        return true
    }

    // "Your own Qt program", made when first opened. With a file: the descriptor.bin it was asked
    // from, which counts while no device is connected; ofDevice: asked from the connected device's own.
    Loader {
        id: ownProgram
        active: false
        sourceComponent: OwnProgramWindow {
            source: programSource
            maker: programMaker
            needs: programNeeds
            programs: ownPrograms
            controller: connectionController
            curveColors: plotDock.curveColors
        }
    }
    function showOwnProgram(localFile, ofDevice) {
        ownProgram.active = true
        if (ofDevice)
            programSource.useDevice()
        ownProgram.item.show("new", localFile ? fileTransfers.urlOfLocalFile(localFile) : "")
    }
    // How the connected device is reached: a program made for it begins there.
    Binding {
        target: programSource
        property: "link"
        value: connectionController.linkEstablished && connectionController.activeMethod
               ? Object.assign({}, connectionController.activeSettings, { method: connectionController.activeMethod.id }) : ({})
    }

    function togglePolling() {
        workspaceActions.pollWatchAction.trigger()
    }
    function togglePanel(dock, item) {
        if (dock.isOpen) dock.close()
        else showDock(dock)
        item.checked = Qt.binding(function() { return dock.isOpen })
    }

    // The window's one log (App's TelemetryLog): what happened, newest first,
    // and what is wrong now, which the status bar counts. The connection's
    // problems, every write, Command, Service and Batch of the panels and the
    // values past their range are put in by the library; the window's own words
    // come from here.
    readonly property var problemsModel: eventLog.problems
    readonly property int errorCount: window.problemsModel.errorCount
    function logEvent(text, problem, source) {
        if (problem) eventLog.error(text, source)
        else eventLog.add(text, source)
    }
    // Whose log it is, on the first line of a saved one and in the name it is
    // offered: the device that was connected last. By its name once it has said it, and
    // never by what is only chosen or was tried in vain.
    readonly property bool deviceThere: connection.ready || connection.filesOnly
    readonly property string deviceSaidName: telemetrySession.shownName
    onDeviceThereChanged: if (deviceThere) eventLog.lines.device = deviceTitle
    onDeviceSaidNameChanged: if (deviceSaidName.length > 0) eventLog.lines.device = deviceSaidName
    Connections {
        target: device
        function onOperationOutcome(outcome) { window.noteCall(outcome) }
    }
    // What was sent to the device and is not answered: a value written from Details or the
    // Watchlist, a Command, a Service, each {what, kind: "write", "command" or "service", path,
    // watch: from the Watchlist} by the key the provider tells it by, at its start and at its end;
    // and how those since ended: 1 done, 2 accepted, more when it was not done or nobody knows.
    property var sent: ({})
    property var answers: ({})
    function noteCall(outcome) {
        if (outcome.result === 0) {
            if (sent[outcome.key] !== undefined)
                return
            const kind = outcome.kind === "command" || outcome.kind === "service" ? outcome.kind : "write"
            sent = Object.assign({}, sent, { [outcome.key]: {
                what: "call:" + outcome.key, kind: kind, path: outcome.path,
                watch: kind === "write" && device.watch.writing && !Object.values(sent).some(other => other.watch) } })
        } else if (sent[outcome.key] !== undefined) {
            const left = Object.assign({}, sent)
            delete left[outcome.key]
            sent = left
            answers = Object.assign({}, answers, { ["call:" + outcome.key]: outcome.result })
            Qt.callLater(window.callEnded)
        }
    }
    // A Batch that writes, executes or calls something is under way: its number, for it has no key.
    property int batchRun: 0
    readonly property bool batchCalling: device.batch.pending
        && (device.batch.kinds.writes > 0 || device.batch.kinds.commands > 0 || device.batch.kinds.services > 0)
    onBatchCallingChanged: {
        if (batchCalling) ++batchRun
        else Qt.callLater(window.callEnded)
    }
    // Closing the window takes none of it back.
    readonly property bool calling: batchCalling
        || (Object.keys(sent).length > 0 && (device.details.busy || device.watch.writing))
    // Its words come after its end, in the same turn.
    onCallingChanged: if (!calling) Qt.callLater(window.callEnded)
    // The first of them that the user has not chosen to close over; null when there is none.
    function awaitedAnswer() {
        if (!calling)
            return null
        const all = Object.values(sent)
        if (batchCalling)
            all.push({ what: "batch:" + batchRun, kind: "batch", path: "", watch: false })
        const open = all.filter(call => !window.closesOver(call.what))
        return open.length > 0 ? open[0] : null
    }
    // The window was asked to close meanwhile, and closes once the answer has
    // come. Any other end leaves it open, with what happened on the screen.
    property bool closingAfterCall: false
    function callEnded() {
        const call = closeDuringCall.call
        const batch = !!call && call.kind === "batch"
        const underWay = !!call && calling && (batch ? batchCalling && call.what === "batch:" + batchRun
                                                     : Object.values(sent).some(other => other.what === call.what))
        const answer = call && answers[call.what] !== undefined ? answers[call.what] : 0
        const done = batch ? !device.batch.attention : answer === 1 || answer === 2
        if (!calling) {
            sent = ({})
            answers = ({})
        }
        if (!closingAfterCall || underWay)
            return
        closingAfterCall = false
        closeDuringCall.end()
        if (done) {
            window.close()
        } else {
            window.stayOpen()
            window.showDock(batch ? batchDock : call && call.watch ? watchDock : endpointDock)
        }
    }

    function switchPerspective(key) {
        const first = !workspaceState.hasSaved(key)
        if (!workspaceState.switchTo(key))
            return false
        // A saved Diagnose layout keeps the tab its owner chose. Only its
        // first/default placement chooses current problems over history.
        if (key === "diagnose" && first)
            showDock(window.problemsModel.count > 0 ? problemsDock : logDock)
        return true
    }
    function resetLayout() {
        if (!workspaceState.resetCurrent())
            return false
        if (workspaceState.currentKey === "diagnose")
            showDock(window.problemsModel.count > 0 ? problemsDock : logDock)
        return true
    }
    Connections {
        target: workspaceState
        function onStateChanged() {
            if (workspaceState.error.length > 0)
                window.problemsModel.raise("workspace.layout", 1, qsTr("Workspace"), workspaceState.error)
            else
                window.problemsModel.resolve("workspace.layout")
        }
    }
    // The project's watched values waiting for a device and its unavailable
    // documents: each one grouped warning, and what changed when it ends.
    ProjectProblems {
        id: projectProblems
        problems: window.problemsModel
        log: eventLog.lines
        presentation: projectPresentation
        session: connection
        naming: deviceNaming
        deviceTitle: window.deviceTitle
    }
    function showDock(dock) {
        return workspaceViews.showDock(dock)
    }

    // A row of a decoded file asks for its endpoint: Details and the Device
    // tree take the endpoint's path (the tree a group's too), the Watchlist
    // and the Plot the value's own. The Plot is a tab beside the Viewer and
    // does not come over it: the status line says what was put on it.
    function showEndpoint(path, place) {
        const panel = treeDock.panel
        if (place === "details" || place === "tree") {
            const index = panel.sourceAtKey(path)
            const found = !!index && index.valid
            if (found && place === "details") {
                panel.requestSelection(index)
                return
            }
            if (place === "tree") {
                showDock(treeDock)
                if (found ? panel.revealKey(path, true) : panel.revealGroupPath(path))
                    return
            }
            statusBar.say(qsTr("The connected device has no %1.").arg(path))
            return
        }
        const leaf = path.substring(path.lastIndexOf("/") + 1)
        const items = [{ kind: /[.\[]/.test(leaf) ? "member" : "field", path: path }]
        if (place === "watchlist" && watchDock.listShown) {
            watchDock.add(items)
            return
        }
        const result = device.drops.drop(items, place)
        statusBar.say(result.message || result.refusal || "")
    }

    // Problems: shown where it is docked, its list given the keyboard.
    function showProblems() {
        showDock(problemsDock)
        // Dock activation restores its previous focus on the next turn.
        // Choose the Problems list after that restoration has completed.
        Qt.callLater(function() { if (problemsDock.isOpen) problemsDock.panel.focusList() })
    }
    // What a problem offers to fix it, by its key.
    function problemFix(key) {
        if (key === "session.connection")
            return connectionController.recoveryPending ? qsTr("Reconnect") : ""
        // The library offers it as long as a press can do something. What is asked has no notifier: "offers" follows it.
        return key.startsWith("transfer:") && window.problemsModel.offers && window.problemsModel.fixOf(key).length > 0
            ? window.problemsModel.fixOf(key) : ""
    }
    // Go to the thing a problem is about.
    function goToProblem(key) {
        if (key === "session.connection") {
            connectButton.forceActiveFocus()
        } else if (key === "session.limitation") {
            showDock(filesDock)
        } else if (key === "session.identity") {
            const identity = deviceFiles.indexOfPath("/telemetry/identity.bin")
            if (identity.valid)
                window.openDeviceFile(deviceFiles.fileAt(identity))
            else
                showDock(filesDock)
        } else if (key === "project.alone" || key === projectProblems.documentsKey) {
            showDock(filesDock)
        } else if (key === "recording.storage") {
            showDock(trendDock)
        } else if (key.startsWith("transfer:")) {
            showDock(transfersDock)
        } else if (key === "watch.range" || key === projectProblems.watchKey) {
            const paths = key === "watch.range" ? device.watch.limits.rangeBeyond : projectPresentation.notFound
            showDock(watchDock)
            if (paths.length > 0)
                Qt.callLater(function() { watchDock.revealPath(paths[0]) })
        } else {
            // It has no place of its own: its line in the Log, opened, says when it began.
            const line = window.problemsModel.lineOf(key)
            showDock(logDock)
            Qt.callLater(function() { if (logDock.isOpen) logDock.panel.reveal(line) })
        }
    }
    function fixProblem(key) {
        if (key === "session.connection") {
            connectionController.retry()
        } else if (key.startsWith("transfer:")) {
            window.problemsModel.fix(key)
            // Begun again, or failed again at once: Transfers shows it. In vain, the problem itself says why. A write to the device is asked about first.
            const row = fileTransfers.rowOfId(key.substring(9))
            if (row >= 0 && fileTransfers.outcomeAt(row) === 0 && (fileTransfers.stateAt(row) !== 4 || window.problemsModel.fixOf(key).length > 0))
                showDock(transfersDock)
        }
    }
    // A copy among the project's was read, saved or written: its tree marks it again.
    Connections {
        target: fileTransfers
        function onFinished(row, state) {
            const localFile = fileTransfers.localFileAt(row)
            window.copiesChanged(localFile)
            if (state === 2)
                window.savedOver(localFile)
        }
    }
    // Ctrl+K: the Device tree comes forward with its search focused.
    function findEndpoint() {
        showDock(treeDock)
        treeDock.panel.find()
    }

    property bool projectChanging: false
    property var afterProjectOpened: null
    // The continuation starts polling: the project, new or opened, takes the
    // Fields already chosen instead of its saved Watchlist.
    property bool afterProjectKeepsWatch: false
    // No project came of it - cancelled, refused or not opened: what waited
    // for one is forgotten, or the next project opened, however much later,
    // would lose its saved Watchlist and start polling by itself.
    function forgetAfterProject() {
        afterProjectOpened = null
        afterProjectKeepsWatch = false
        if (!project.active) files.cancelAwaiting()
    }
    function startRecordedWatch(polling) {
        if (watchRecording.busy || projectChanging) return
        if (watchRecording.hasUnsavedTerminal) {
            unsavedRecording.open()
            return
        }
        if (!requireProject(function() { window.startRecordedWatch(polling) }, true)) return
        if (!watchRecording.begin(polling)) projectProblem(watchRecording.refusal.length > 0 ? watchRecording.refusal : watchRecording.error)
    }
    function stopRecordedWatch() {
        if (watchRecording.busy || watchRecording.awaiting.length > 0) watchRecording.stop()
        else device.watch.stop()
    }
    Connections {
        target: watchRecording
        function onChanged() {
            // Of a recording that breaks off again and again the Log has one line, which counts: told, below.
            const problems = window.problemsModel
            // Another recording puts it right; that it goes on is told, and a project that is closed takes it along.
            const detail = watchRecording.errorDetail.length > 0 ? [watchRecording.errorDetail] : []
            if (watchRecording.error.length === 0)
                watchRecording.wentOn || !watchRecording.busy ? problems.withdraw("recording.storage") : problems.resolve("recording.storage")
            else if (watchRecording.repeats)
                problems.raiseSaid("recording.storage", 2, qsTr("History"), watchRecording.error, "", detail)
            else
                problems.raise("recording.storage", 2, qsTr("History"), watchRecording.error, "", detail)
        }
        function onFinished(databasePath) {
            projectFiles.refresh()
            closeWhileSaving.end()
            if (!window.closingAfterRecording) return
            window.closingAfterRecording = false
            // What could not be saved is said, and the window waits for that to be read.
            if (watchRecording.accepted !== watchRecording.committed) {
                window.stayOpen()
                window.projectProblem(watchRecording.error)
            } else {
                Qt.callLater(window.close)
            }
        }
    }
    // What a project is not changed in the middle of. The picture on the Arrays
    // tab is read again and again while it is in sight and is nobody's work: with
    // it the connection's own word says nothing, and the others say theirs.
    function occupied() {
        return projectImport.active || fileTransfers.activeCount > 0 || device.watch.active || device.details.busy || watchRecording.busy ||
               (arraysDock.underWay ? device.watch.pending || device.watch.writing || deviceFiles.loading : connection.busy)
    }
    // Why another project can't take the place of this one now.
    function projectOccupied() {
        if (watchRecording.waiting)
            return qsTr("%1 Stop it, or wait a moment, to change the project.").arg(watchRecording.status)
        if (!watchRecording.busy || device.watch.active)
            return qsTr("Stop polling and wait for current operations and file transfers before changing the project.")
        const saving = qsTr("The recording is still being saved. The project can be changed when that has ended.")
        return watchRecording.held.length > 0 ? saving + " " + watchRecording.held : saving
    }
    function projectProblem(message) {
        projectError.message = message
        projectError.open()
    }
    function requireProject(continuation, keepsWatch) {
        if (project.active) return true
        afterProjectOpened = continuation
        afterProjectKeepsWatch = keepsWatch === true
        projectRequired.polling = keepsWatch === true
        projectRequired.open()
        return false
    }
    // A recent project: opened, or, when its file is not there, the question
    // what to do about it.
    function openRecent(path) {
        projectRequired.close()
        if (!recentProjects.exists(path)) {
            projectNotFound.ask(path)
            return false
        }
        return window.openProject(path)
    }
    // New: the in-app dialog (a name, a location, the file they make). Open:
    // the system's dialog, for a .tproj or an older project's project.json.
    function chooseProject(creating) {
        projectRequired.close()
        if (creating) {
            newProjectDialog.show(window.newProjectLocation())
        } else {
            if (project.active)
                openProjectDialog.currentFolder = fileTransfers.urlOfLocalFile(window.parentFolder(project.rootPath))
            openProjectDialog.open()
        }
    }
    function parentFolder(path) {
        const parent = String(path).substring(0, String(path).lastIndexOf("/"))
        return parent.endsWith(":") || parent.length === 0 ? parent + "/" : parent
    }
    // Where New offers to put a project: beside the one in use, else Documents.
    function newProjectLocation() {
        return project.active ? window.parentFolder(project.rootPath)
                              : fileTransfers.localFileOf(StandardPaths.writableLocation(StandardPaths.DocumentsLocation))
    }
    // A project from before the file asks once before it is converted; the
    // command line converts without asking, and the Log says so.
    function openProject(path) {
        const older = project.olderProject(path)
        if (typeof older.name === "string") {
            convertProject.path = path
            convertProject.name = older.name
            convertProject.fileName = older.fileName
            convertProject.open()
            return false
        }
        return activateProject(path, false)
    }
    function activateProject(path, creating) {
        // Another project is on its way in: what waits is waiting for that one.
        if (projectChanging) return false
        if (occupied() || projectCopy.active) {
            forgetAfterProject()
            projectProblem(projectOccupied())
            return false
        }
        const finish = function() {
            // A modal edit decision can outlive the earlier idle check.
            if (occupied() || projectCopy.active) {
                window.forgetAfterProject()
                window.projectProblem(window.projectOccupied())
                return
            }
            if (project.active && !window.saveProjectThen(function() { window.activateProject(path, creating) })) return
            window.projectChanging = true
            const another = project.active
            const opened = creating ? project.create(path) : project.open(path)
            if (!opened) {
                window.projectChanging = false
                window.forgetAfterProject()
                window.projectProblem(project.error)
                return
            }
            // Transfers were drained and edits resolved before publishing the
            // new storage root. A project change never reconnects or polls.
            // Without one before it, what is open is what waited for this one.
            while (another && openFiles.count > 0) openFiles.close(openFiles.count - 1)
            // The steps were the other project's: they go, said only when
            // there were any (UR-1).
            const lost = workspaceHistory.count > 0
            // Without a device the other project's rows would stay under this
            // one while its own values wait for a device: they go with it.
            if (!creating && !connection.ready)
                device.watch.clear()
            // One made while another was open starts clean. With none open
            // the window holds what the user chose for it.
            if (creating && another)
                clearProjectView()
            workspaceHistory.clear()
            if (lost)
                statusBar.say(qsTr("Opened %1. Earlier changes can no longer be undone.").arg(project.name))
            window.chosenDownloadFolder = ""
            const chosenWatch = window.afterProjectOpened !== null && window.afterProjectKeepsWatch
            Qt.callLater(function() { window.restoreProject(creating, chosenWatch) })
        }
        unsavedChanges.askAll(openFiles, finish)
        return true
    }
    function saveProject() {
        return saveProjectThen(null)
    }
    // afterMissing: what to do once the project is closed without saving, when
    // its file turns out to be gone (the window close, a switch).
    // closing: the window is closing, so a write that fails asks whether to
    // close without saving instead of only refusing, every time.
    function saveProjectThen(afterMissing, closing) {
        if (!project.active) return true
        if (projectChanging || projectImport.active) return false
        if (project.fileMissing()) {
            projectMissing.ask(typeof afterMissing === "function" ? afterMissing : null, closing === true)
            return false
        }
        const state = captureProjectState()
        if (!state)
            return false
        if (!workspaceState.save()) {
            window.writeFailed(workspaceState.error, closing === true)
            return false
        }
        if (!project.saveState(state)) {
            window.writeFailed(project.error, closing === true)
            return false
        }
        return true
    }
    // A write that failed: the Problem dialog, or when the window is closing
    // the question that lets the user close without it.
    function writeFailed(why, closing) {
        if (closing) closeWithoutSaving.ask(why)
        else projectProblem(why)
    }
    // The open project's state as the window shows it, for Save and Save as;
    // null, with the problem shown, when it cannot be taken.
    // The Plots of the open project were not put back from its file: its
    // livePlot and livePlots stand as the file holds them.
    property bool plotsUnrestored: false
    function captureProjectState() {
        const state = Object.assign({}, project.state)
        const viewModes = ({})
        for (const view of viewerDock.tabs.viewers()) {
            if (!view.content) continue
            const relative = project.relativePath(view.content.localFile)
            if (relative.length > 0)
                viewModes[relative] = view.mode
        }
        const presentation = projectPresentation.capture(viewModes)
        // A project that was not restored keeps its file's own Watchlist and
        // open documents: only what was restored is written.
        if (presentation.unrestored !== true) {
            if (!presentation.watchlist || !presentation.openFiles) {
                projectProblem(projectPresentation.error)
                return null
            }
            Object.assign(state, presentation)
        }
        state.recordingView = recordedTraces.capture()
        if (!window.plotsUnrestored) {
            // The live Plot (LP-1f): the curves chosen, in order, and their looks.
            state.livePlot = device.plot.traces ? device.plot.traces.capture() : (project.state.livePlot || ({}))
            // Plot 2 to Plot 5 (LP-2), each its own curves; where each is, the layout keeps.
            state.livePlots = device.plot.traces ? extraPlots.map(dock => ({ number: dock.number,
                plot: dock.plotTraces ? dock.plotTraces.capture() : ({}) })) : (project.state.livePlots || [])
        }
        state.arrays = arraysDock.capture()
        state.filesExplorer = filesDock.explorer.state()
        // The Device tree's values (PV-2): off by default, and how often.
        state.devicePreviews = { values: treeDock.panel.previewValues, intervalMs: treeDock.panel.previewInterval }
        state.currentPerspective = workspaceState.currentKey
        // The last connection made with this project open: never a secret,
        // never connected by itself.
        if (window.projectConnection)
            state.connection = window.projectConnection
        return state
    }
    // Save project as: a copy in a new folder, made off the window's thread;
    // the window then works in the copy, and the project stays as it is.
    property string copyTarget: ""
    function saveProjectAs() {
        if (!project.active || projectChanging) return false
        if (occupied() || projectCopy.active) {
            projectProblem(projectOccupied())
            return false
        }
        const ask = function() {
            newProjectDialog.showSaveAs(window.parentFolder(project.rootPath), qsTr("%1 copy").arg(project.name))
        }
        unsavedChanges.askAll(openFiles, ask)
        return true
    }
    function copyProject(file, leaveRecordingsOut) {
        if (!project.active || projectChanging || occupied()) {
            projectProblem(projectOccupied())
            return false
        }
        const state = captureProjectState()
        if (!state) return false
        // Saved first, unless its file is gone: then the copy is the way out.
        if (!project.fileMissing() && (!workspaceState.save() || !project.saveState(state))) {
            projectProblem(workspaceState.error.length > 0 ? workspaceState.error : project.error)
            return false
        }
        // The history's database closes while it is copied.
        recordedTraces.restore(({}))
        window.copyTarget = file
        if (!projectCopy.start(file, state, leaveRecordingsOut)) {
            recordedTraces.restore(state.recordingView || ({}))
            projectProblem(projectCopy.error)
            return false
        }
        copyProgress.open()
        return true
    }
    property bool closingAfterCopy: false
    Connections {
        target: projectCopy
        function onFinished(file, error, cancelled) {
            copyProgress.close()
            const folder = window.nativePath(window.parentFolder(String(window.copyTarget).replace(/\\/g, "/")))
            // Made: the window works in the copy now, unless it is closing.
            if (file.length > 0 && !window.closingAfterCopy) {
                // The Trend's database was closed for the copy: the project
                // it stays in shows it again before that project is saved.
                if (project.active && !project.fileMissing())
                    recordedTraces.restore(project.state.recordingView || ({}))
                const open = function() { window.activateProject(file, false) }
                if (project.fileMissing()) window.closeProject(true, open)
                else open()
                return
            }
            if (project.active)
                recordedTraces.restore(project.state.recordingView || ({}))
            if (cancelled) {
                window.logEvent(qsTr("Save as cancelled. Nothing was left in %1.").arg(folder), false, qsTr("Project"))
            } else if (error.length > 0) {
                window.logEvent(error, true, qsTr("Project"))
                if (!window.closingAfterCopy) window.projectProblem(error)
            }
            if (window.closingAfterCopy) {
                window.closingAfterCopy = false
                Qt.callLater(window.close)
            }
        }
    }
    Dialog {
        id: copyProgress
        objectName: "copyProgressDialog"
        title: qsTr("Saving a copy of %1").arg(project.name)
        width: Math.min(480, window.width - 2 * Type.groupSpacing)
        anchors.centerIn: Overlay.overlay
        modal: true
        closePolicy: Popup.NoAutoClose
        contentItem: ColumnLayout {
            spacing: Type.padding
            Label {
                objectName: "copyProgressText"
                Layout.fillWidth: true
                text: qsTr("Copying %1 of %2").arg(projectCopy.sizeText(projectCopy.copied))
                                            .arg(projectCopy.sizeText(projectCopy.total))
                textFormat: Text.PlainText
            }
            ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, projectCopy.total)
                value: projectCopy.copied
            }
        }
        footer: DialogButtonBox {
            Button {
                objectName: "copyProgressCancel"
                text: projectCopy.cancelling ? qsTr("Cancelling…") : qsTr("Cancel")
                enabled: !projectCopy.cancelling
                onClicked: projectCopy.cancel()
            }
        }
    }
    // The Device tree's values as a project saved them; off when it did not,
    // and an interval outside 1 to 10 s is not taken.
    function restoreDevicePreviews(saved) {
        const previews = saved && typeof saved === "object" ? saved : ({})
        if (typeof previews.intervalMs === "number" && previews.intervalMs >= 1000 && previews.intervalMs <= 10000)
            treeDock.panel.previewInterval = Math.round(previews.intervalMs)
        treeDock.panel.previewValues = previews.values === true
    }
    // The live Plot as a project saved it: its curves plotted again in their
    // order and colours, each waiting for its first reading if it has none.
    function restoreLivePlot(saved) {
        if (!device.plot.traces) return true
        return device.plot.traces.restore(saved && typeof saved === "object" ? saved : ({}))
    }
    // Plot 2 to Plot 5 (LP-2) as a project saved them: each one saved gets
    // its curves back, the others none.
    function restoreExtraPlots(saved) {
        // A list the project kept reaches JavaScript as a sequence, not
        // always an Array (Qt 6.12): taken by its length.
        const kept = saved && typeof saved.length === "number" ? Array.from(saved) : []
        let whole = true
        for (const dock of extraPlots) {
            if (!dock.plotTraces) continue
            const entry = kept.find(item => item && item.number === dock.number)
            whole = dock.plotTraces.restore(entry && entry.plot && typeof entry.plot === "object" ? entry.plot : ({})) && whole
        }
        return whole
    }
    function restoreProject(keepCurrentWatch, chosenWatch) {
        if (!project.active) return
        const state = project.state
        restoreProjectConnection(state.connection)
        filesDock.explorer.restoreState(state.filesExplorer)
        restoreDevicePreviews(state.devicePreviews)
        if (!recordedTraces.restore(state.recordingView || ({})))
            projectProblem(recordedTraces.problem)
        plotsUnrestored = false
        // A project made of what is on show keeps the array too.
        if (keepCurrentWatch !== true)
            arraysDock.restore(state.arrays)
        if (keepCurrentWatch === true) {
            // A new project adopts the Fields already chosen by its user,
            // connected or not. It must not clear them in the middle of
            // Start -> Choose project.
            if (!projectPresentation.adoptCurrentWatch()) {
                forgetAfterProject()
                projectProblem(projectPresentation.error)
            }
        } else if (!projectPresentation.restore(window.withChosenWatch(state, chosenWatch === true), chosenWatch === true)) {
            // Said once, and the file is left as it is: its Watchlist, open
            // documents and Plots are written back only when they were restored.
            plotsUnrestored = true
            restoreLivePlot(({}))
            restoreExtraPlots([])
            projectProblem(projectPresentation.error + " " +
                           qsTr("The project file keeps its saved Watchlist, open documents and Plots as they are."))
        } else {
            restoreFileViews(state.openFiles)
            if (![restoreLivePlot(state.livePlot), restoreExtraPlots(state.livePlots)].every(Boolean)) {
                plotsUnrestored = true
                projectProblem(qsTr("Some curves of the saved Plot could not be restored. The project file keeps its saved Plots as they are."))
            }
        }
        projectChanging = false
        const continuation = afterProjectOpened
        forgetAfterProject()
        if (continuation) Qt.callLater(continuation)
    }
    // The view each saved document was shown in: decoded, table, text or hex.
    function restoreFileViews(saved) {
        // A sequence, as in restoreExtraPlots: taken by its length.
        const documents = saved && typeof saved.length === "number" ? Array.from(saved) : []
        for (const document of documents) {
            const view = document.viewMode ? viewerDock.tabs.viewerOf(project.filePath(document.path)) : null
            if (view)
                view.mode = document.viewMode
        }
    }
    // A project opened to start polling: its files come back, and the
    // Watchlist stays the one the user chose before it was asked for.
    function withChosenWatch(state, chosen) {
        if (!chosen || !connection.ready)
            return state
        // Not capture(): the project is not restored yet, and the user's choice wins.
        const live = projectPresentation.chosenWatch()
        if (!live.fields)
            return state
        // The values are the user's; how the project shows its Watchlist stays
        // its own, with the limits and formats set on the chosen ones added.
        const own = state.watchlist && state.watchlist.view
        if (own && live.view)
            live.view = Object.assign({}, live.view, own, {
                limits: Object.assign({}, own.limits, live.view.limits),
                rowFormats: Object.assign({}, own.rowFormats, live.view.rowFormats)
            })
        return Object.assign({}, state, { watchlist: live })
    }
    // The connection last made with the open project: {method, settings,
    // label}, saved with it and selected when it opens; nothing connects.
    property var projectConnection: null
    // A device given on the command line is selected over the project's, once.
    property bool keepStartSelection: !!(startSelection && startSelection.method)
    function restoreProjectConnection(saved) {
        const valid = !!saved && typeof saved === "object" && typeof saved.method === "string" &&
                      !!saved.settings && typeof saved.settings === "object" &&
                      connectionController.methodById(saved.method) !== null
        const active = connectionController.activeMethod
        projectConnection = valid ? { method: saved.method, settings: saved.settings,
                                      label: typeof saved.label === "string" ? saved.label : "" }
            // A project without one, opened while connected, keeps this one.
            : connectionController.linkEstablished && active
            ? { method: active.id, settings: connectionController.activeSettings,
                label: active.label(connectionController.activeSettings) } : null
        const keep = keepStartSelection
        keepStartSelection = false
        if (valid && !keep && !connectionController.linkBusy)
            connectionController.select(projectConnection.method, projectConnection.settings)
    }
    Connections {
        target: connectionController
        function onRemembered(method, settings, label) {
            if (project.active)
                window.projectConnection = { method: method, settings: settings, label: label }
        }
    }
    // The open project's values, how they were shown and read, and its Plots
    // go with it: the next project is not to start with them.
    function clearProjectView() {
        device.watch.clear()
        projectPresentation.resetView()
        arraysDock.restore(({}))
        restoreLivePlot(({}))
        restoreExtraPlots([])
    }
    // Close project: the window as without one. Its documents close and its
    // Watchlist, Plot and history go with it; a connected device stays.
    // withoutSaving: its file is gone (Project file missing). after: what
    // waited for the project to close.
    function closeProject(withoutSaving, after) {
        if (!project.active || projectChanging) return false
        if (occupied() || projectCopy.active) {
            projectProblem(projectOccupied())
            return false
        }
        const finish = function() {
            if (occupied() || projectCopy.active) {
                window.projectProblem(window.projectOccupied())
                return
            }
            if (withoutSaving !== true && !window.saveProjectThen(function() { window.closeProject(true, after) })) return
            window.projectChanging = true
            while (openFiles.count > 0) openFiles.close(openFiles.count - 1)
            window.chosenDownloadFolder = ""
            project.close()
            clearProjectView()
            restoreDevicePreviews(({}))
            filesDock.explorer.restoreState(({}))
            window.projectConnection = null
            // The steps were the closed project's: a new history starts, as
            // when the project changes (ProjectState's generation).
            workspaceHistory.clear()
            window.projectChanging = false
            if (typeof after === "function") Qt.callLater(after)
        }
        unsavedChanges.askAll(openFiles, finish)
        return true
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).split("/").join("\\") : String(path)
    }
    NewProjectDialog {
        id: newProjectDialog
        project: window.activeProject
        paths: window.transfersModel
        copier: projectCopy
        planner: projectPlan
        onCreateRequested: function(file) {
            newProjectDialog.close()
            window.activateProject(file, true)
        }
        onCopyRequested: function(file, leaveRecordingsOut) {
            newProjectDialog.close()
            window.copyProject(file, leaveRecordingsOut)
        }
        onOpenRequested: function(path) { window.openProject(path) }
        onOwnProgramRequested: window.showOwnProgram("")
        onRejected: window.forgetAfterProject()
    }
    FileDialog {
        id: openProjectDialog
        objectName: "openProjectDialog"
        title: qsTr("Open project")
        acceptLabel: qsTr("Open")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Telemetry project (*.tproj)"), qsTr("Older Telemetry project (project.json)")]
        onAccepted: window.openProject(fileTransfers.localFileOf(selectedFile))
        onRejected: window.forgetAfterProject()
    }
    Dialog {
        id: convertProject
        objectName: "convertProjectDialog"
        property string path: ""
        property string name: ""
        property string fileName: ""
        title: qsTr("Convert an older project")
        width: Math.min(480, window.width - 2 * Type.groupSpacing)
        anchors.centerIn: Overlay.overlay
        modal: true
        contentItem: Label {
            objectName: "convertProjectText"
            text: qsTr("%1 was made by an earlier version. Opening it adds %2 to its folder; open the project from that file from now on. Earlier versions can no longer open it. Recordings and files stay where they are.")
                  .arg(convertProject.name).arg(convertProject.fileName)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button {
                objectName: "convertProjectAccept"
                text: qsTr("Convert and open")
                highlighted: true
                onClicked: {
                    convertProject.close()
                    window.activateProject(convertProject.path, false)
                }
            }
            Button {
                objectName: "convertProjectCancel"
                text: qsTr("Cancel")
                onClicked: convertProject.reject()
            }
        }
        onRejected: window.forgetAfterProject()
    }
    // The question about edits not saved, cancelled: the project it stood
    // before is not opened.
    Connections {
        target: unsavedChanges
        function onRejected() { window.forgetAfterProject() }
    }
    // Polling and files need a project: which one, naming what waits for it.
    Dialog {
        id: projectRequired
        objectName: "projectRequiredDialog"
        property bool polling: false
        title: qsTr("Open a project first")
        width: Math.min(480, window.width - 2 * Type.groupSpacing)
        anchors.centerIn: Overlay.overlay
        modal: true
        contentItem: ColumnLayout {
            spacing: Type.padding
            Label {
                objectName: "projectRequiredText"
                Layout.fillWidth: true
                text: projectRequired.polling
                      ? qsTr("Polling records its values into a project. Open or create one, and polling starts.")
                      : qsTr("Files you open or download are kept in a project. Open or create one, and the file opens.")
                wrapMode: Text.Wrap
            }
            RecentProjectRows {
                objectName: "projectRequiredRecent"
                Layout.fillWidth: true
                visible: count > 0
                projects: window.recentList
                shown: 5
                onOpenRequested: function(path) { window.openRecent(path) }
                onEmptied: requiredNew.forceActiveFocus(Qt.TabFocusReason)
            }
        }
        footer: DialogButtonBox {
            Button { id: requiredNew; text: qsTr("New project…"); onClicked: window.chooseProject(true) }
            Button { text: qsTr("Open project…"); onClicked: window.chooseProject(false) }
            Button { text: qsTr("Cancel"); onClicked: { window.forgetAfterProject(); projectRequired.close() } }
        }
        onAboutToShow: recentProjects.check()
        onRejected: window.forgetAfterProject()
    }
    // A recent project whose file is not where it was.
    Dialog {
        id: projectNotFound
        objectName: "projectNotFoundDialog"
        property string path: ""
        readonly property string fileName: path.substring(path.lastIndexOf("/") + 1)
        readonly property string folder: window.nativePath(path.substring(0, path.lastIndexOf("/")))
        function ask(file) {
            path = file
            open()
        }
        title: qsTr("Project not found")
        width: Math.min(480, window.width - 2 * Type.groupSpacing)
        anchors.centerIn: Overlay.overlay
        modal: true
        contentItem: Label {
            objectName: "projectNotFoundText"
            text: qsTr("%1 is not in %2. It may have been moved or renamed, or be on a drive that is not connected.")
                  .arg(projectNotFound.fileName).arg(projectNotFound.folder)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button {
                objectName: "projectNotFoundFind"
                text: qsTr("Find it…")
                highlighted: true
                onClicked: {
                    projectNotFound.close()
                    openProjectDialog.currentFolder = fileTransfers.urlOfLocalFile(window.parentFolder(projectNotFound.path))
                    openProjectDialog.open()
                }
            }
            Button {
                objectName: "projectNotFoundRemove"
                text: qsTr("Remove from the list")
                onClicked: {
                    window.forgetAfterProject()
                    recentProjects.remove(projectNotFound.path)
                    projectNotFound.close()
                }
            }
            Button {
                objectName: "projectNotFoundCancel"
                text: qsTr("Cancel")
                onClicked: projectNotFound.reject()
            }
        }
        onRejected: window.forgetAfterProject()
    }
    // The open project's file was renamed, moved or deleted: it cannot be
    // saved where it was, and saving never makes it again.
    Dialog {
        id: projectMissing
        objectName: "projectMissingDialog"
        property var after: null
        property bool closing: false // The window closes, not the project alone.
        readonly property string fileName: project.file.substring(project.file.lastIndexOf("/") + 1)
        function ask(continuation, windowCloses) {
            after = continuation
            closing = windowCloses
            open()
        }
        title: qsTr("Project file missing")
        width: Math.min(480, window.width - 2 * Type.groupSpacing)
        anchors.centerIn: Overlay.overlay
        modal: true
        contentItem: Label {
            objectName: "projectMissingText"
            text: qsTr("%1 is no longer in %2, so the project cannot be saved there. If you renamed or moved it, close the project and open the file from its new place.")
                  .arg(projectMissing.fileName).arg(window.nativePath(project.rootPath))
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button {
                objectName: "projectMissingSaveAs"
                text: qsTr("Save project as…")
                highlighted: true
                onClicked: {
                    projectMissing.after = null
                    projectMissing.close()
                    window.stayOpen()
                    window.saveProjectAs()
                }
            }
            Button {
                objectName: "projectMissingClose"
                text: qsTr("Close without saving")
                onClicked: {
                    const after = projectMissing.after
                    projectMissing.after = null
                    projectMissing.close()
                    if (projectMissing.closing) window.closeWithoutProject()
                    else window.closeProject(true, after)
                }
            }
            Button {
                objectName: "projectMissingCancel"
                text: qsTr("Cancel")
                onClicked: projectMissing.reject()
            }
        }
        onRejected: {
            after = null
            window.forgetAfterProject()
            window.stayOpen()
        }
    }
    Dialog {
        id: projectError
        objectName: "projectErrorDialog"
        property string message: ""
        title: qsTr("Project")
        width: Math.min(480, window.width - 2 * Type.groupSpacing)
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok
        contentItem: Label { text: projectError.message; wrapMode: Text.Wrap }
    }
    ProjectSettings {
        id: projectSettings
        project: window.activeProject
        presentation: projectPresentation
        onNameAccepted: function(name) {
            if (project.rename(name)) close()
        }
    }
    // A .tproj opened without the folder it was made in: its documents and
    // recordings stayed behind. One problem, until another project opens.
    function showProjectAlone() {
        if (project.active && project.alone)
            window.problemsModel.raise("project.alone", 1, qsTr("Project"),
                qsTr("%1 has no files beside it: its recordings and files were not copied with it.")
                    .arg(project.file.substring(project.file.lastIndexOf("/") + 1)))
        else
            window.problemsModel.resolve("project.alone")
    }
    Connections {
        target: project
        function onStateChanged() { window.showProjectAlone() }
    }
    // The connected device's folder in the project, made when it is missing; "" without a project, and
    // until the device has said who it is.
    function deviceFolder() { return files.deviceFolder() }
    // The name it takes without an identity.
    Binding {
        target: window.files
        property: "deviceLabel"
        value: connectionController.activeFolderName
    }
    // A copy saved, read again or written: the project's tree marks it again, as the device's does by itself.
    function copiesChanged(localFile) {
        projectFiles.refreshDeviceState(localFile)
    }
    Connections {
        target: openFiles
        function onFileSaved(localFile) { window.copiesChanged(localFile) }
    }
    // FL-1f: the device's firmware changed since the project's copy of its
    // descriptor was read; or it is another device, where it does not say which
    // one it is. That copy was kept as a device version, once for
    // each fingerprint, and the Log says so; the copy itself stays until the
    // device's file is read again, its viewer saying it is not the connected
    // device's. Once a connection.
    function sayOtherFirmware(facts) {
        const start = function(fingerprint) { return String(fingerprint).substring(2, 6).toLowerCase() }
        if (facts.problem !== undefined)
            window.logEvent(qsTr("The project's descriptor is not the connected device's (%1… against %2…), and could not be kept as a device version: %3")
                            .arg(start(facts.copy)).arg(start(facts.connected)).arg(facts.problem), true, qsTr("Files"))
        else
            window.logEvent((connection.deviceId.length > 0
                             ? qsTr("The project's descriptor is not the connected device's (%1… against %2…): the firmware changed. It is kept as a device version in %3.")
                             : qsTr("The project's descriptor is not the connected device's (%1… against %2…): the firmware changed, or it is another device, for it does not say which one it is. It is kept as a device version in %3."))
                            .arg(start(facts.copy)).arg(start(facts.connected))
                            .arg(project.relativePath(facts.version)), false, qsTr("Files"))
        window.copiesChanged(facts.version || "")
    }
    // Whether anything was ever downloaded into the open project; nothing is
    // made to find out.
    function downloadsExist() {
        return project.active && fileTransfers.folderHasFiles(project.deviceFilesRoot)
    }
    function showDeviceFolder() {
        if (!project.active) return
        const all = project.deviceFilesRoot
        const folder = connection.ready || connection.filesOnly ? deviceFolder() : all
        if (fileTransfers.makeFolder(folder))
            Qt.openUrlExternally(fileTransfers.urlOfLocalFile(folder))
    }
    // One file is saved where a save dialog says, several into a chosen folder
    // under their device paths; a place chosen once is offered again. The first
    // offered is the project's files folder, never the one of its copies.
    property url chosenDownloadFolder
    function downloadFolder() {
        return chosenDownloadFolder.toString().length > 0 ? chosenDownloadFolder
                                                          : fileTransfers.urlOfLocalFile(project.documentsRoot)
    }
    DownloadQuestions {
        id: downloadQuestions
        files: window.files
        onStarted: function(folder) { window.downloadStarted(folder) }
        onRefused: window.sayNotBegun(qsTr("Transfers"))
        onPlaceRequested: function(chosen) { window.downloadFiles(chosen) }
    }
    function downloadStarted(folder) {
        chosenDownloadFolder = fileTransfers.urlOfLocalFile(folder)
        showPanelByName("transfers")
    }
    // The Viewer's tab for a local file; null without one. Whether a file is one
    // however its letters are written the disk says, and the library asks it.
    function tabOf(localFile) {
        const row = openFiles.rowOf(String(localFile))
        return row < 0 ? null : viewerDock.tabs.viewers().find(viewer => openFiles.rowOf(viewer.content.localFile) === row) ?? null
    }
    // Downloaded over a file that is open in the Viewer: its tab shows what is
    // there now; with edits not saved it is asked. A copy of the project's, read
    // to be shown, tells its tab itself.
    function savedOver(localFile) {
        const viewer = files.amongCopies(localFile) ? null : tabOf(localFile)
        if (viewer && viewer.content.modified)
            downloadedOver.ask(viewer.content.localFile)
    }
    DownloadedOverDialog {
        id: downloadedOver
        contentOf: function(localFile) {
            const viewer = openFiles.count > 0 ? window.tabOf(localFile) : null
            return viewer ? viewer.content : null
        }
        before: function(localFile) {
            void window.copiesTold
            return openFiles.count > 0 && window.files.factsOf(localFile).outside === true
        }
    }
    // Where the device's file is open beside a changed copy: whose this one is, "device" or "yours"; "" else.
    function whoseIs(localFile) {
        void copiesTold
        const all = openFiles.count > 1 ? viewerDock.tabs.viewers().map(function(viewer) { return files.factsOf(viewer.content.localFile) }) : []
        return files.factsOf(localFile).latest === true ? "device" : all.some(function(facts) { return facts.latest === true && facts.copy === localFile }) ? "yours" : ""
    }
    // The library's word that a tab and its file on the disk are to be compared anew.
    property int copiesTold: 0
    property int writesTold: 0
    function downloadFiles(selection) {
        if (!project.active) {
            const paths = selection.map(function(file) { return file.path })
            requireProject(function() {
                const current = paths.map(function(path) { return deviceFiles.fileAt(deviceFiles.indexOfPath(path)) })
                                     .filter(function(file) { return file.path !== undefined })
                window.downloadFiles(current)
            })
            return
        }
        const readable = selection.filter(function(file) { return !file.sizeKnown || file.readable })
        const start = downloadFolder()
        fileTransfers.makeFolder(fileTransfers.localFileOf(start))
        if (readable.length === 1) {
            saveFileDialog.pending = readable[0]
            saveFileDialog.currentFolder = start
            saveFileDialog.selectedFile = fileTransfers.urlOfLocalFile(
                fileTransfers.localPathFor(fileTransfers.localFileOf(start), readable[0].name))
            saveFileDialog.open()
        } else if (readable.length > 1) {
            saveFolderDialog.pending = readable
            saveFolderDialog.currentFolder = start
            saveFolderDialog.open()
        }
    }
    // Open: a tab in the Viewer at once, which follows the read of the device's
    // copy in its folder and then shows the file, or says why it could not.
    // Open with gives the view ("table", "text", "hex"), or "external" to hand
    // the copy to another program once it is read.
    function openDeviceFile(file) {
        openDeviceFileAs(file, "")
    }
    function openDeviceFileAs(file, view) {
        // Several asked for at once wait for the project together.
        const asked = (afterProjectOpened && afterProjectOpened.files || []).concat([{ path: file.path, view: view }])
        const go = function() { asked.forEach(function(each) { window.openDeviceFileAs(each, each.view) }) }
        go.files = asked
        if (requireProject(go) && !files.open(file.path, view))
            sayNotBegun(qsTr("Files"))
    }
    // What the library could not begin, in its words; at the foot in a few of the window's own where those are too long for it. Again and again it is one line of the Log that counts.
    function sayNotBegun(source, few) {
        statusBar.say(few || files.problem)
        eventLog.lines.record({ severity: Telemetry.Error, source: source, text: files.problem, join: true })
    }
    // The project, by its name, whose folder the reason names as the place of the copy; "" where that is not the reason.
    function otherProjectIn(why, copy) {
        const at = copy.indexOf("/devices/")
        const folder = at > 0 ? copy.substring(0, at) : ""
        if (folder.length === 0 || folder === project.rootPath || why.split("\\").join("/").indexOf(folder) < 0)
            return ""
        const known = recentProjects.entries.find(each => each.path.substring(0, each.path.lastIndexOf("/")) === folder)
        return known ? known.name : folder.substring(folder.lastIndexOf("/") + 1)
    }
    Connections {
        target: window.files
        // Its tab is there, in the view that was asked for; beside a copy that was changed, the device's.
        function onOpening(path, file, view, beside) { viewerDock.showFile(file) }
        function onCopiesChanged() { ++window.copiesTold }
        // A way on that was pressed in Problems or in Transfers came to nothing. The tabs say it too, where they are on show.
        function onRefused(why, copy) {
            const other = window.otherProjectIn(why, copy)
            window.sayNotBegun(qsTr("Files"), other.length === 0 ? "" : Format.fill(qsTr("%1 is of the project %2: open that first"), window.tabOf(copy)?.content.called ?? copy.substring(copy.lastIndexOf("/") + 1), other))
        }
        // One more has begun: its row and how far it is.
        function onWritingChanged() {
            const now = window.files.writing.length
            if (now > window.writesTold)
                window.showPanelByName("transfers")
            window.writesTold = now
        }
        // One that is opened past the window's own lists without a project: that is asked for, and the library opens the
        // file as soon as there is one. In front once the project's own layout is there.
        function onFolderWanted() {
            window.requireProject(function() {
                if (window.currentViewer()) viewerDock.showFile(window.currentViewer().content.localFile)
            })
        }
        // One that waited for its turn and was not begun after all: the connection ended, or the device lists it no more.
        function onFinished(path, problem) {
            if (problem.length > 0 && problem === window.files.problem)
                window.sayNotBegun(qsTr("Files"))
        }
        function onOtherFirmware(facts) { window.sayOtherFirmware(facts) }
        // One that was changed by hand, perhaps, or written to a device that has forgotten it: where it is now.
        function onVersionKept(path, file) {
            window.logEvent(Format.fill(window.files.factsOf(file).yours === true
                                        ? qsTr("%1: the device has another one than you wrote to it. Yours is kept as %2")
                                        : qsTr("%1: the version before is kept as %2"),
                                        window.files.called(path), downloadQuestions.nativePath(file)), false, qsTr("Files"))
        }
    }
    ReplaceCopyDialog {
        id: replaceCopy
        files: window.files
    }
    // Whether the viewer's copy is being written to the device.
    function uploading(viewer) {
        return fileTransfers.activeCount >= 0 && !!viewer && !!viewer.content
               && fileTransfers.uploading(viewer.content.localFile)
    }
    // The Viewer's tabs, for the menus, the keys and the checks: those with edits not saved are asked about first.
    function viewerFiles(which) {
        return viewerDock.tabs.viewers().filter(which).map(function(viewer) { return viewer.content.localFile })
    }
    function showViewerTab(row) { viewerFiles((viewer, at) => at === row).forEach(file => viewerDock.showFile(file)) }
    function closeViewerTab(row) { viewerDock.tabs.close(viewerFiles((viewer, at) => at === row)) }
    function closeOtherViewerTabs() { viewerDock.tabs.close(viewerFiles(viewer => viewer !== viewerDock.tabs.current)) }
    function closeAllViewerTabs() { viewerDock.tabs.close(viewerFiles(() => true)) }
    // Quitting with edits not saved asks first.
    property bool quitting: false
    property bool closingAfterImport: false
    Connections {
        target: projectImport
        function onFinished(localFile, error) {
            if (window.closingAfterImport) {
                window.closingAfterImport = false
                Qt.callLater(window.close)
                return
            }
            if (localFile.length > 0)
                window.openLocalFile(localFile)
            else if (error.length > 0)
                window.projectProblem(error)
        }
    }
    // Called by the native close filter before docking sees the Close event.
    // Refusing a close must leave every dock and unsaved editor in place.
    property bool closeDecisionPending: false
    property bool closingAfterRecording: false
    // What the user chose to close over, "Close now": a file being written, "file:" and its row's
    // id; an answer awaited, sent[..].what; the recording, "recording:" and its run. Closing may
    // ask about several, one after the other, and each is asked about once: a choice stands until
    // the window has closed or stays open after all, and is of no use for anything else, since
    // another file, answer or run has a name of its own.
    property var closeApprovals: []
    function closesOver(what) { return closeApprovals.includes(what) }
    function closeOver(whats) {
        closeApprovals = closeApprovals.concat(whats)
        Qt.callLater(window.close)
    }
    // Cancel at any question, or an end that is to be read: the window stays open, and the next
    // time it is closed everything is asked again.
    function stayOpen() {
        closeApprovals = []
        abandonSave = false
        closingAfterWrite = false
        closingAfterCall = false
        closingAfterRecording = false
    }
    // The user chose to close without the project and layout written.
    property bool abandonSave: false
    // The same, chosen because the project's file is gone. The project is not closed first: polling
    // or a recording would refuse that, and the window with it. The layout is saved still.
    function closeWithoutProject() {
        if (!workspaceState.save()) {
            writeFailed(workspaceState.error, true)
            return
        }
        abandonSave = true
        Qt.callLater(window.close)
    }
    // The user chose to wait for a write to the device to end, then close:
    // only when it was written and read back the same. Any other end leaves
    // the window open.
    property bool closingAfterWrite: false
    // The writes waited for, by the ids of their rows. One cancelled before
    // its turn has no outcome, as a download has none.
    property var awaitedWrites: []
    // Whether a file is being written to the device (an upload, running or
    // waiting): closing now would cut it part way.
    function writingToDevice() { return writesToDevice().length > 0 }
    function writesToDevice() {
        const ids = []
        if (fileTransfers.activeCount > 0)
            for (let row = 0; row < fileTransfers.rowCount(); ++row)
                if (fileTransfers.uploading(fileTransfers.localFileAt(row))) ids.push(fileTransfers.idAt(row))
        return ids
    }
    Connections {
        target: fileTransfers
        // The summary changes before the end is told: the close waits a turn.
        function onSummaryChanged() {
            if (window.closingAfterWrite && !window.writingToDevice())
                Qt.callLater(window.closeAfterWrite)
        }
        function onFinished(row) {
            const outcome = fileTransfers.outcomeAt(row)
            // 1: written, and read back the same.
            if (outcome === 1 || outcome === 0 && !window.awaitedWrites.includes(fileTransfers.idAt(row)))
                return
            // Cut by the user's choice: how it ends is nothing to the close.
            if (window.closesOver("file:" + fileTransfers.idAt(row)))
                return
            const waited = window.closingAfterWrite
            if (waited || closeDuringWrite.visible)
                window.stayOpen()
            if (!window.writingToDevice())
                closeDuringWrite.close()
            // Tried again from its row in Transfers, it has no question of its
            // own: the row says what happened.
            if (waited)
                Qt.callLater(function() { if (window.files.question.what !== "write") window.showDock(transfersDock) })
        }
    }
    function closeAfterWrite() {
        if (!window.closingAfterWrite || window.writingToDevice())
            return
        window.closingAfterWrite = false
        window.close()
    }
    function prepareWindowClose(shouldSaveLayout) {
        commandPalette.dismiss()
        if (window.quitting)
            return true
        // Asked again while the recording is being saved: what it waits for, and the ways out.
        if (closingAfterRecording) {
            closeWhileSaving.open()
            return false
        }
        if (closingAfterCall) {
            closeDuringCall.open()
            return false
        }
        if (projectChanging || closeDecisionPending || closingAfterImport || closingAfterCopy || closingAfterWrite) return false
        if (watchRecording.hasUnsavedTerminal) {
            unsavedRecording.next = window.close
            unsavedRecording.open()
            return false
        }
        if (projectImport.active) {
            window.closingAfterImport = true
            projectImport.cancel()
            return false
        }
        // A file being written to the device is cut part way by closing: asked first.
        if (window.writesToDevice().some(id => !window.closesOver("file:" + id))) {
            closeDuringWrite.open()
            return false
        }
        // An answer is waited for, and asked about when it takes long.
        const call = window.awaitedAnswer()
        if (call) {
            window.closingAfterCall = true
            closeDuringCall.begin(call)
            return false
        }
        // A copy being saved stops first, and leaves nothing.
        if (projectCopy.active) {
            window.closingAfterCopy = true
            projectCopy.cancel()
            return false
        }
        const persist = function() {
            if (window.abandonSave) return true
            if (project.active) return window.saveProjectThen(function() { window.close() }, true)
            if (!shouldSaveLayout || workspaceState.save()) return true
            window.writeFailed(workspaceState.error, true)
            return false
        }
        const finishRecording = function() {
            if (!watchRecording.busy || window.closesOver("recording:" + watchRecording.runId)) return true
            window.closingAfterRecording = true
            closeWhileSaving.begin()
            watchRecording.stop()
            return false
        }
        if (openFiles.modifiedNames().length === 0) {
            if (!persist()) return false
            if (!finishRecording()) return false
            window.quitting = true
            return true
        }
        closeDecisionPending = true
        unsavedChanges.askAll(openFiles, function() {
            window.closeDecisionPending = false
            if (!persist()) return
            if (!finishRecording()) return
            window.quitting = true
            window.close()
        })
        return false
    }
    onClosing: function(close) {
        // Normally the filter has already approved and saved. The fallback
        // still refuses loss if a nonstandard host bypasses that filter.
        if (!window.quitting) close.accepted = window.prepareWindowClose(false)
    }
    UnsavedChangesDialog {
        id: unsavedChanges
        onRejected: {
            window.closeDecisionPending = false
            window.stayOpen()
        }
    }
    // The project or its layout could not be written while the window closes:
    // the reason in words, and the way out the missing-file case also has.
    Dialog {
        id: closeWithoutSaving
        objectName: "closeWithoutSavingDialog"
        property string why: ""
        function ask(text) {
            why = text
            open()
        }
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(window.width - 2 * Type.groupSpacing, 560)
        modal: true
        title: project.active ? qsTr("The project could not be saved") : qsTr("The window's layout could not be saved")
        onRejected: window.stayOpen()
        contentItem: Label {
            objectName: "closeWithoutSavingText"
            text: qsTr("%1\n\nClose without saving, or cancel and try again once the problem is cleared.")
                      .arg(closeWithoutSaving.why)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button {
                objectName: "closeWithoutSavingClose"
                text: qsTr("Close without saving")
                onClicked: {
                    closeWithoutSaving.close()
                    window.abandonSave = true
                    Qt.callLater(window.close)
                }
            }
            Button {
                objectName: "closeWithoutSavingCancel"
                text: qsTr("Cancel")
                primary: true
                onClicked: closeWithoutSaving.reject()
            }
        }
    }
    // A write to the device is running as the window closes. Waiting for it
    // to end is the default; closing now cuts it, and only when chosen.
    Dialog {
        id: closeDuringWrite
        objectName: "closeDuringWriteDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(window.width - 2 * Type.groupSpacing, 560)
        modal: true
        title: qsTr("Writing to the device")
        onOpened: waitForWrite.forceActiveFocus()
        onRejected: window.stayOpen()
        contentItem: Label {
            text: qsTr("A file is being written to the device. Closing now stops it part way, and the device's file may be left part old and part new.")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button {
                id: waitForWrite
                objectName: "closeDuringWriteWait"
                text: qsTr("Wait for it to end")
                primary: true
                onClicked: {
                    closeDuringWrite.close()
                    window.awaitedWrites = window.writesToDevice()
                    window.closingAfterWrite = true
                    if (!window.writingToDevice()) {
                        window.closingAfterWrite = false
                        Qt.callLater(window.close)
                    }
                }
            }
            Button {
                objectName: "closeDuringWriteNow"
                text: qsTr("Close now")
                onClicked: {
                    closeDuringWrite.close()
                    window.closingAfterWrite = false
                    window.closeOver(window.writesToDevice().map(id => "file:" + id))
                }
            }
            Button {
                objectName: "closeDuringWriteCancel"
                text: qsTr("Cancel")
                onClicked: closeDuringWrite.reject()
            }
        }
    }
    Dialog {
        id: unsavedRecording
        objectName: "unsavedRecordingDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(window.width - 2 * Type.groupSpacing, 560)
        modal: true
        title: qsTr("Readings that are not in the recording")
        standardButtons: Dialog.Cancel
        onRejected: {
            next = null
            window.stayOpen()
        }
        // What was asked for and goes on once they are put away: closing the window.
        property var next: null
        ColumnLayout {
            width: parent.width
            spacing: Type.spacing
            Label {
                objectName: "unsavedRecordingWords"
                Layout.fillWidth: true
                text: watchRecording.unsavedWords
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: Theme.textPrimary
            }
            Label {
                Layout.fillWidth: true
                visible: watchRecording.hasUnsavedTerminal && !watchRecording.unsavedDiscardable
                text: qsTr("The recording is just ending. They can be put away in a moment.")
                wrapMode: Text.Wrap
                color: Theme.textSecondary
            }
            Button {
                text: qsTr("Copy")
                enabled: watchRecording.hasUnsavedTerminal
                onClicked: Clipboard.setText(watchRecording.unsavedTerminalJson())
            }
            Button {
                // What goes on then is said before the press.
                text: unsavedRecording.next ? qsTr("Discard and close") : qsTr("Discard")
                enabled: watchRecording.unsavedDiscardable
                onClicked: {
                    const next = unsavedRecording.next
                    if (!watchRecording.discardUnsavedTerminal())
                        return
                    unsavedRecording.next = null
                    unsavedRecording.close()
                    if (next)
                        Qt.callLater(next)
                }
            }
        }
    }
    function currentViewer() { return viewerDock.tabs.current }
    // The file the toolbar, File › Save and the Edit menu act on: the Viewer's
    // tab in front, while the Viewer is open.
    readonly property var frontViewer: viewerDock.isOpen ? currentViewer() : null
    function showInFolder(localPath) {
        const path = String(localPath).replace(/\\/g, "/")
        Qt.openUrlExternally(fileTransfers.urlOfLocalFile(path.substring(0, path.lastIndexOf("/"))))
    }
    // The Viewer's tabs from everywhere in the window: close, next, previous. The
    // file's own keys are the tabs', while they have the keyboard.
    Shortcut {
        sequence: "Ctrl+W"
        enabled: viewerDock.isOpen && openFiles.count > 0
        onActivated: window.currentViewer().closeRequested()
    }
    Shortcut {
        sequence: "Ctrl+Shift+W"
        enabled: viewerDock.isOpen && openFiles.count > 0
        onActivated: window.closeAllViewerTabs()
    }
    // Ctrl+S saves the file in front from anywhere in the window; inside the
    // Viewer its own Ctrl+S does, so the two are never both on. The Device
    // files list keeps Ctrl+S for Download.
    Shortcut {
        sequences: [StandardKey.Save]
        enabled: !!window.frontViewer && !window.frontViewer.activeFocus && window.frontViewer.content.modified
        onActivated: window.frontViewer.save()
    }
    // File › Open file…: any file, read in the Viewer with no connection
    // needed - first in the device folder, where downloads are.
    function chooseFileToOpen() {
        if (!requireProject(function() { window.chooseFileToOpen() })) return
        openFileDialog.currentFolder = fileTransfers.urlOfLocalFile(project.rootPath)
        openFileDialog.open()
    }
    function openLocalFile(localFile) {
        if (localFile.length === 0)
            return -1
        if (!requireProject(function() { window.openLocalFile(localFile) })) return -1
        if (project.relativePath(localFile).length === 0) {
            if (!projectImport.start(localFile)) projectProblem(projectImport.error)
            return -1
        }
        if (localFile.toLowerCase().endsWith(".sqlite")) {
            if (recordedTraces.open(localFile)) workspaceViews.show("trend")
            else projectProblem(recordedTraces.problem)
            return -1
        }
        // Activating a file already open must focus its existing draft, never
        // reload disk bytes over unsaved edits.
        // A copy of a device's file is that file, as when opened from the
        // device: its record names the device's path.
        const existing = openFiles.rowOf(localFile)
        const row = existing >= 0 ? existing : openFiles.open(localFile, fileTransfers.devicePathOf(localFile))
        viewerDock.showFile(localFile)
        return row
    }
    FileDialog {
        id: openFileDialog
        title: qsTr("Open a file in the Viewer")
        fileMode: FileDialog.OpenFile
        onAccepted: window.openLocalFile(fileTransfers.localFileOf(selectedFile))
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        enabled: viewerDock.isOpen && openFiles.count > 1
        onActivated: viewerDock.tabs.step(1)
    }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: viewerDock.isOpen && openFiles.count > 1
        onActivated: viewerDock.tabs.step(-1)
    }
    // Whether what was chosen on that connection is of the device that is there now; it is said where not.
    function sameConnection(number, what) {
        if (number === files.connectionNumber)
            return true
        const words = files.connectionNumber === 0 ? qsTr("%1 not downloaded: the connection has ended. Connect and choose again.").arg(what)
                                                   : qsTr("%1 not downloaded: the connection is another one now. Choose again.").arg(what)
        statusBar.say(words)
        window.logEvent(words, true, qsTr("Transfers"))
        return false
    }
    FileDialog {
        id: saveFileDialog
        property var pending: null
        // The connection it was chosen on: the next one may be another device, with a file of the same path.
        property int connectionNumber: 0
        onVisibleChanged: if (visible) connectionNumber = window.files.connectionNumber
        // What it is called among the files of that one.
        property string called: ""
        onPendingChanged: if (pending) called = window.files.called(pending.path)
        title: qsTr("Download a device file")
        fileMode: FileDialog.SaveFile
        onAccepted: {
            const file = pending, local = fileTransfers.localFileOf(selectedFile)
            const folder = local.substring(0, local.lastIndexOf("/"))
            pending = null
            if (!file || !window.sameConnection(connectionNumber, called)
                || downloadQuestions.amongCopies([local], [file], folder))
                return
            // The connection may have ended while the place was chosen.
            if (window.files.download(file.path, local))
                window.downloadStarted(folder)
            else
                window.sayNotBegun(qsTr("Transfers"))
        }
        onRejected: pending = null
    }
    FolderDialog {
        id: saveFolderDialog
        property var pending: []
        property int connectionNumber: 0
        onVisibleChanged: if (visible) connectionNumber = window.files.connectionNumber
        // Two at least: one file has the dialog above.
        title: qsTr("Download %1 device files into a folder").arg(pending.length)
        onAccepted: {
            const chosen = pending
            pending = []
            if (window.sameConnection(connectionNumber, qsTr("%1 device files").arg(chosen.length)))
                downloadQuestions.ask(chosen, fileTransfers.localFileOf(selectedFolder))
        }
        onRejected: pending = []
    }

    // For telemetry-qt-client-checks: the connection's state as the window shows it.
    property alias selectedId: connectionController.selectedId
    property alias selectionProblem: connectionController.selectionProblem
    property alias selectionText: connectionController.selectionText
    property alias activeText: connectionController.activeText
    property alias methodWindowOffered: connectionController.methodWindowOffered
    function select(id, settings) { return connectionController.select(id, settings) }
    function menuTexts() { return window.menuBar.texts() }
    function newestLogEntry() {
        return eventLog.lines.newest()
    }
    // "Show as a picture" in a row's menu: the Arrays tab in front, with that array.
    function showArray(path) {
        arraysDock.panel.path = path
        return showPanelByName("arrays")
    }
    // Open a panel by its role.
    function showPanelByName(name) {
        return workspaceViews.show(name)
    }
    // Layout checks: a state that differs from the default in every saved
    // aspect, so restoring nothing cannot pass.
    function prepareNonDefaultLayout() {
        showDock(batchDock)
        treeDock.isFloating = true
        trendDock.isFloating = true
        endpointDock.close()
        return batchDock.isOpen && treeDock.isOpen && treeDock.isFloating && trendDock.isOpen &&
               trendDock.isFloating && !endpointDock.isOpen
    }
    function layoutState() {
        return {
            restored: restartLayoutRestored,
            batch: batchDock.isOpen,
            tree: treeDock.isOpen,
            treeFloating: treeDock.isFloating,
            trend: trendDock.isOpen,
            trendFloating: trendDock.isFloating,
            endpoint: endpointDock.isOpen,
            watch: watchDock.isOpen
        }
    }
}
