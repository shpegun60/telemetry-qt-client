// Telemetry Client window: the header, the menus, and the reusable Telemetry UX
// panels in movable docks. The connection's state and actions live in
// connection/ConnectionController.qml. Design: doc/WINDOW_DESIGN.md. MIT.
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW
import "connection"

ApplicationWindow {
    id: window
    readonly property QtObject activeProject: project
    readonly property QtObject recentList: recentProjects
    readonly property QtObject localProjectFiles: projectFiles
    readonly property QtObject remoteFiles: deviceFiles
    readonly property QtObject transfersModel: fileTransfers
    width: 1360
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    // The device's own name when it gives one, else where the program connected.
    // Nothing moves while Windows' "Animation effects" is off (DD-1): every
    // panel follows Motion.reduced, read at start and on a settings change.
    readonly property bool reducedMotion: Motion.reduced
    // More Plots (LP-2): Plot 2 to Plot 5, each with its own curves on the
    // Watchlist's readings (WatchTraces.newPlot). They are made at start, so
    // the layout keeps their places like any panel's; View > New Plot opens
    // the first one closed, emptied, as a tab beside the Plot.
    component ExtraPlotDock: KDDW.DockWidget {
        id: extra
        required property int number
        // The window: an inline component sees none of its file's ids.
        required property var host
        readonly property string name: qsTr("Plot %1").arg(number)
        readonly property var plotTraces: device.watchTraces ? device.watchTraces.newPlot(extra) : null
        uniqueName: "telemetry.plot." + number
        title: name
        // Its steps go where the Plot's go, each step undoing its own Plot.
        Binding {
            target: extra.plotTraces
            property: "history"
            value: device.watchTraces ? device.watchTraces.history : null
            when: !!extra.plotTraces
        }
        onIsFocusedChanged: if (isFocused && plotTraces) host.lastPlotTraces = plotTraces
        // Closed while it took Ctrl+P: the Plot takes it again.
        onIsOpenChanged: if (!isOpen && host.lastPlotTraces === plotTraces) host.lastPlotTraces = device.watchTraces
        Rectangle {
            property var kddockwidgets_min_size: Qt.size(320, 220)
            anchors.fill: parent
            color: Theme.surfaceWindow
            TracePlot {
                objectName: "livePlot" + extra.number
                anchors.fill: parent
                reducedMotion: extra.host.reducedMotion
                visible: !connection.filesOnly
                traces: extra.plotTraces
            }
        }
    }
    readonly property var extraPlots: [plotDock2, plotDock3, plotDock4, plotDock5]
    // The first of them closed, or null when all are open.
    readonly property var freePlot: {
        for (const dock of extraPlots)
            if (dock && !dock.isOpen)
                return dock
        return null
    }
    // The Plot the Watchlist's Ctrl+P and row menu put values on: the one
    // last in focus, the Plot until another was.
    property var lastPlotTraces: device.watchTraces
    function newPlot() {
        const dock = freePlot
        if (!dock)
            return false
        // New means empty: its curves from before go (no step).
        if (dock.plotTraces)
            dock.plotTraces.restore(({}))
        plotDock.addDockWidgetAsTab(dock)
        dock.setAsCurrentTab()
        lastPlotTraces = dock.plotTraces
        return true
    }
    readonly property string deviceTitle: connection.deviceName.length > 0 ? connection.deviceName : activeText
    readonly property string applicationTitle: project.active ? qsTr("%1 — Telemetry Client").arg(project.name) : qsTr("Telemetry Client")
    title: connection.filesOnly ? qsTr("%1 (files only) — %2").arg(deviceTitle.length > 0 ? deviceTitle : qsTr("Device")).arg(applicationTitle)
         : connection.ready && deviceTitle.length > 0 ? qsTr("%1 — %2").arg(deviceTitle).arg(applicationTitle) : applicationTitle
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
        history: connectionHistory
        methods: connectionMethods
        initialSelection: startSelection
        connectInitially: connectAtStart
        onLogged: function(text, problem) { window.logEvent(text, problem, qsTr("Connection")) }
        // A method connecting again keeps its window open.
        onReleased: if (!connectionController.reopening && methodWindow.status === Loader.Ready) methodWindow.item.close()
    }

    WorkspaceViews {
        id: workspaceViews
        // name: the panel's title; menuText: the View menu's words, with
        // its mnemonic and, where there is one, its keys.
        entries: [
            { key: "tree", name: qsTr("Device tree"), menuText: qsTr("&Device tree"), dock: treeDock },
            { key: "watch", name: qsTr("Watchlist"), menuText: qsTr("&Watchlist"), dock: watchDock },
            { key: "plot", name: qsTr("Plot"), menuText: qsTr("&Plot"), dock: plotDock },
            { key: "trend", name: qsTr("Trend"), menuText: qsTr("&Trend"), dock: trendDock },
            { key: "details", name: qsTr("Details"), menuText: qsTr("D&etails"), dock: endpointDock },
            { key: "files", name: qsTr("Files"), menuText: qsTr("F&iles"), dock: filesDock },
            { key: "problems", name: qsTr("Problems"), menuText: qsTr("Pro&blems\tCtrl+Shift+M"), dock: problemsDock },
            { key: "transfers", name: qsTr("Transfers"), menuText: qsTr("Tra&nsfers"), dock: transfersDock },
            { key: "log", name: qsTr("Log"), menuText: qsTr("&Log"), dock: logDock },
            { key: "viewer", name: qsTr("Viewer"), menuText: qsTr("&Viewer"), dock: viewerDock },
            { key: "batch", name: qsTr("Batch"), menuText: qsTr("&Batch"), dock: batchDock, advanced: true },
            { key: "compare", name: qsTr("Compare"), menuText: qsTr("&Compare"), dock: compareDock, advanced: true },
            { key: "own", name: qsTr("Your own panel"), menuText: qsTr("&Your own panel"), dock: exampleDock, advanced: true },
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

    ClearRecordings {
        id: clearRecordings
        recordings: projectRecordings
        onFinished: function(text, complete) { window.logEvent(text, !complete, qsTr("History")) }
    }

    EndpointDiscardDialog {
        id: endpointDiscard
        objectName: "endpointDiscardDialog"
        coordinator: endpointSelection
        sourcePanel: treePanel
        hostWindow: window
        panelTitle: workspaceViews.titleFor("details")
    }
    EndpointDiscardDialog {
        id: compareEndpointDiscard
        objectName: "compareEndpointDiscardDialog"
        coordinator: compareEndpointSelection
        sourcePanel: compareTreePanel
        hostWindow: window
        panelTitle: workspaceViews.titleFor("compare")
    }
    Connections {
        target: endpointSelection
        function onActivated() { window.showDock(endpointDock) }
    }
    Connections {
        target: compareEndpointSelection
        function onActivated() { window.showDock(compareDock) }
    }

    header: ToolBar {
        topPadding: Type.tight
        bottomPadding: Type.tight
        background: Rectangle { color: Theme.surfaceBar }
        RowLayout {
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
                primary: !connectionController.linkBusy
                         && !(connectionController.recoveryPending && device.watchCount === 0)
                action: connectionController.linkBusy ? workspaceActions.disconnectAction : workspaceActions.connectAction
                text: connection.connecting ? qsTr("Cancel") : connection.ready || connection.filesOnly ? qsTr("Disconnect")
                    : connectionController.recoveryPending ? qsTr("Reconnect") : qsTr("Connect")
                ToolTip.visible: connectionController.recoveryPending && (hovered || visualFocus)
                ToolTip.text: connectionController.recoveryExplanation
            }
            ConnectionChip {
                controller: connectionController
                session: connection
                panelOpen: selector.panelOpen
                onDetailsRequested: workspaceActions.problemsAction.trigger()
            }
            PollingChip {
                provider: device
                visible: device.watchActive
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
                writeBlocked: deviceWriter.blocked(window.frontViewer)
                writing: window.uploading(window.frontViewer)
                onWriteRequested: deviceWriter.ask(window.frontViewer)
            }
            Item { Layout.fillWidth: true }
            HeaderButton {
                objectName: "allowChanges"
                action: workspaceActions.allowChangesAction
                text: device.allowMutations ? qsTr("Changes allowed · Lock") : qsTr("Read-only")
                tone: device.allowMutations ? "warning" : "neutral"
                ToolTip.visible: hovered
                ToolTip.text: device.allowMutations ? qsTr("Writes, Commands and Services are allowed. Click to lock.")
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
        paletteAction: commandPaletteAction
        viewer: window.frontViewer
        fileCount: openFiles.count
        writeBlocked: deviceWriter.blocked(window.frontViewer)
        writing: window.uploading(window.frontViewer)
        onWriteRequested: deviceWriter.ask(window.frontViewer)
        onRenameRequested: renameDevice.open()
        onCloseOthersRequested: window.closeOtherViewerTabs(viewerTabs.currentIndex)
        onCloseAllRequested: window.closeAllViewerTabs()
        panels: workspaceViews.panels
        advancedPanels: workspaceViews.advancedPanels
        onPanelToggled: function(dock, item) { window.togglePanel(dock, item) }
        onMethodWindowRequested: window.showMethodWindow()
        onDeviceMenuOpening: downloadsExist = window.downloadsExist()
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
        problems: window.problemsModel
        transfers: fileTransfers
        zoom: uiZoom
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
        history: workspaceHistory
        folderAfter: function() {
            const folder = window.deviceFolder()
            const name = folder.substring(folder.lastIndexOf("/") + 1)
            return { name: name, followed: name.length > 0 && name === fileTransfers.deviceFolderName() }
        }
    }

    WriteToDevice {
        id: deviceWriter
        transfers: fileTransfers
        files: deviceFiles
        session: connection
        provider: device
        viewerFiles: openFiles
        deviceName: connection.deviceName.length > 0 ? connection.deviceName : connectionController.activeFolderName
        deviceFolder: function() { return window.deviceFolder() }
        onDeviceVersionRequested: function(devicePath) { window.openDeviceVersion(devicePath) }
        onWriteStarted: window.showPanelByName("transfers")
        viewerFor: function(localFile) {
            const row = openFiles.rowOf(localFile)
            return row >= 0 ? viewerPages.itemAt(row) : null
        }
    }

    KDDW.DockingArea {
        id: docks
        anchors.fill: parent
        uniqueName: "telemetry-qt-client"
        KDDW.DockWidget {
            id: watchDock
            uniqueName: "telemetry.watch"
            title: workspaceViews.titleFor("watch")
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(400, 240)
                anchors.fill: parent
                color: Theme.surfaceWindow
                WatchlistPanel {
                    visible: !connection.filesOnly
                    anchors.fill: parent
                    provider: device
                    plotTraces: window.lastPlotTraces
                    reducedMotion: window.reducedMotion
                    operationActive: watchRecording.busy
                    startHandler: function(polling) { window.startRecordedWatch(polling) }
                    stopHandler: function() { window.stopRecordedWatch() }
                    expanded: true
                    collapsible: false
                    framed: false
                    // The status bar already says how polling went.
                    statusShown: false
                }
                StartCard {
                    anchors.fill: parent
                    controller: connectionController
                    session: connection
                    project: window.activeProject
                    projects: window.recentList
                    projectConnection: window.projectConnection
                    newProjectAction: workspaceActions.newProjectAction
                    openProjectAction: workspaceActions.openProjectAction
                    visible: !connection.ready && !connection.filesOnly && device.watchCount === 0
                    onProjectRequested: function(path) { window.openRecent(path) }
                }
                ColumnLayout {
                    objectName: "filesOnlyCard"
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 2 * Type.groupSpacing, 480)
                    visible: connection.filesOnly
                    spacing: Type.padding
                    Label {
                        text: qsTr("Telemetry is unavailable")
                        font.pointSize: Type.heading
                        font.weight: Type.headingWeight
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                    Label {
                        objectName: "filesOnlyReason"
                        text: connection.limitationText
                        color: Theme.textSecondary
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                    // The way on, as the card's one button; details as a link.
                    Button {
                        objectName: "filesOnlyOpenFiles"
                        highlighted: true
                        text: qsTr("Open device files")
                        onClicked: window.showPanelByName("files")
                    }
                    LinkButton {
                        objectName: "filesOnlyDetails"
                        tint: Theme.textSecondary
                        text: qsTr("Show details in Problems")
                        onClicked: workspaceActions.problemsAction.trigger()
                    }
                }
            }
        }
        KDDW.DockWidget {
            id: treeDock
            uniqueName: "telemetry.tree"
            title: workspaceViews.titleFor("tree")
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(230, 220)
                anchors.fill: parent
                color: Theme.surfaceWindow
                EndpointTreePanel {
                    id: treePanel
                    anchors.fill: parent
                    reducedMotion: window.reducedMotion
                    visible: !connection.filesOnly
                    provider: device
                    framed: false
                    openOnLoad: false
                    selectionHandler: function(index) { return endpointSelection.request(index) }
                    emptyText: connectionController.recoveryPending
                        ? qsTr("Reconnect to see the device's Fields, Commands and Services.")
                        : qsTr("Connect to see the device's Fields, Commands and Services.")
                }
                Label {
                    objectName: "filesOnlyTreeHint"
                    anchors.centerIn: parent
                    width: parent.width - 2 * Type.groupSpacing
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: connection.filesOnly
                    // The Watchlist's card explains; the other docks say it once, quietly.
                    text: qsTr("No telemetry on this device.")
                    font.pointSize: Type.caption
                    color: Theme.textMuted
                }
            }
        }
        // The live Plot (LP-1): what the Watchlist reads, following the
        // newest reading; values are put on it from the Watchlist's menu.
        KDDW.DockWidget {
            id: plotDock
            uniqueName: "telemetry.plot"
            title: workspaceViews.titleFor("plot")
            onIsFocusedChanged: if (isFocused && device.watchTraces) window.lastPlotTraces = device.watchTraces
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(320, 220)
                anchors.fill: parent
                color: Theme.surfaceWindow
                TracePlot {
                    objectName: "livePlot"
                    anchors.fill: parent
                    reducedMotion: window.reducedMotion
                    visible: !connection.filesOnly
                    traces: device.watchTraces
                }
                Label {
                    objectName: "filesOnlyPlotHint"
                    anchors.centerIn: parent
                    width: parent.width - 2 * Type.groupSpacing
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: connection.filesOnly
                    text: qsTr("No telemetry on this device.")
                    font.pointSize: Type.caption
                    color: Theme.textMuted
                }
            }
        }
        ExtraPlotDock { id: plotDock2; number: 2; host: window }
        ExtraPlotDock { id: plotDock3; number: 3; host: window }
        ExtraPlotDock { id: plotDock4; number: 4; host: window }
        ExtraPlotDock { id: plotDock5; number: 5; host: window }
        KDDW.DockWidget {
            id: trendDock
            uniqueName: "telemetry.trend"
            title: workspaceViews.titleFor("trend")
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(320, 220)
                anchors.fill: parent
                color: Theme.surfaceWindow
                Loader {
                    anchors.fill: parent
                    sourceComponent: TrendContent {
                        watchlistShown: watchDock.isOpen
                        onShowWatchlistRequested: workspaceViews.show("watch")
                        onShowInFolderRequested: function(localPath) { window.showInFolder(localPath) }
                    }
                }
                Label {
                    objectName: "filesOnlyTrendHint"
                    anchors.centerIn: parent
                    width: parent.width - 2 * Type.groupSpacing
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: connection.filesOnly && !recordedTraces.hasDatabase
                    // The Watchlist's card explains; the other docks say it once, quietly.
                    text: qsTr("No telemetry on this device.")
                    font.pointSize: Type.caption
                    color: Theme.textMuted
                }
            }
        }
        KDDW.DockWidget {
            id: endpointDock
            uniqueName: "telemetry.endpoint"
            title: workspaceViews.titleFor("details")
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(300, 200)
                anchors.fill: parent
                color: Theme.surfaceWindow
                // What Details sends is not undone: Ctrl+Z here says so (UR-1).
                EndpointPanel {
                    id: detailsPanel
                    objectName: "detailsPanel"
                    anchors.fill: parent
                    reducedMotion: window.reducedMotion
                    visible: !connection.filesOnly
                    provider: device
                    framed: false
                    UndoScope.refusal: detailsPanel.undoRefusal
                }
                Label {
                    objectName: "filesOnlyDetailsHint"
                    anchors.centerIn: parent
                    width: parent.width - 2 * Type.groupSpacing
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: connection.filesOnly
                    // The Watchlist's card explains; the other docks say it once, quietly.
                    text: qsTr("No telemetry on this device.")
                    font.pointSize: Type.caption
                    color: Theme.textMuted
                }
            }
        }
        KDDW.DockWidget {
            id: batchDock
            uniqueName: "telemetry.batch"
            title: workspaceViews.titleFor("batch")
            Rectangle {
                anchors.fill: parent
                color: Theme.surfaceWindow
                BatchPanel { anchors.fill: parent; provider: device; reducedMotion: window.reducedMotion }
            }
        }
        KDDW.DockWidget {
            id: compareDock
            uniqueName: "telemetry.compare"
            title: workspaceViews.titleFor("compare")
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(560, 300)
                anchors.fill: parent
                color: Theme.surfaceWindow
                // A second device: nothing here is a step of the workspace,
                // and Ctrl+Z does nothing (UR-1).
                UndoScope.inert: true
                SplitView {
                    anchors.fill: parent
                    orientation: width < 600 ? Qt.Vertical : Qt.Horizontal
                    EndpointTreePanel {
                        id: compareTreePanel
                        objectName: "compareTreePanel"
                        reducedMotion: window.reducedMotion
                        selectionHandler: function(index) { return compareEndpointSelection.request(index) }
                        framed: false
                        openOnLoad: false
                        // Its Watchlist is not the one on screen: no watching here.
                        watchBoxes: false
                        SplitView.preferredWidth: 240
                        SplitView.preferredHeight: 230
                        SplitView.minimumWidth: 220
                        SplitView.minimumHeight: 160
                        provider: compareDevice
                    }
                    EndpointPanel {
                        SplitView.fillWidth: true
                        SplitView.fillHeight: true
                        SplitView.minimumWidth: 300
                        reducedMotion: window.reducedMotion
                        SplitView.minimumHeight: 200
                        provider: compareDevice
                    }
                }
            }
        }
        KDDW.DockWidget {
            id: exampleDock
            uniqueName: "example.own"
            title: workspaceViews.titleFor("own")
            Rectangle {
                anchors.fill: parent
                color: Theme.surface
                Label {
                    anchors.centerIn: parent
                    width: parent.width - 32
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: qsTr("Put your own QML here: it gets the same `device` provider and connection.")
                    color: Theme.textSecondary
                }
            }
        }
        KDDW.DockWidget {
            id: logDock
            uniqueName: "telemetry.log"
            title: workspaceViews.titleFor("log")
            LogPanel {
                anchors.fill: parent
                log: eventLog
                shown: eventLogShown
                onSaveRequested: function(capturedText, title) {
                    saveLogDialog.capturedText = capturedText
                    saveLogDialog.title = title
                    saveLogDialog.open()
                }
            }
        }
        KDDW.DockWidget {
            id: filesDock
            uniqueName: "telemetry.files"
            title: workspaceViews.titleFor("files")
            FilesExplorer {
                id: filesExplorer
                property var kddockwidgets_min_size: Qt.size(300, 220)
                anchors.fill: parent
                project: window.activeProject
                projectFiles: window.localProjectFiles
                deviceFiles: window.remoteFiles
                transfers: window.transfersModel
                importer: projectImport
                deviceName: window.deviceTitle
                newProjectAction: workspaceActions.newProjectAction
                openProjectAction: workspaceActions.openProjectAction
                settingsProjectAction: workspaceActions.projectSettingsAction
                recentProjects: window.recentList
                onRecentProjectRequested: function(path) { window.openRecent(path) }
                onDownloadRequested: function(selection) { window.downloadFiles(selection) }
                onOpenRequested: function(file) { window.openDeviceFile(file) }
                onOpenWithRequested: function(file, view) { window.openDeviceFileAs(file, view) }
                onLocalFileRequested: function(localFile) { window.openLocalFile(localFile) }
                onShowInFolderRequested: function(localPath) {
                    if (localPath === project.rootPath)
                        Qt.openUrlExternally(fileTransfers.urlOfLocalFile(localPath))
                    else window.showInFolder(localPath)
                }
            }
        }
        // What is wrong now, errors first (the designer's spec): at the bottom
        // with Transfers and the Log, shown by the status bar's counts or
        // Ctrl+Shift+M, never by itself.
        KDDW.DockWidget {
            id: problemsDock
            uniqueName: "telemetry.problems"
            title: window.problemsModel.count > 0 ? qsTr("%1 %L2").arg(workspaceViews.titleFor("problems")).arg(window.problemsModel.count)
                                                 : workspaceViews.titleFor("problems")
            ProblemsPanel {
                id: problemsPanel
                property var kddockwidgets_min_size: Qt.size(300, 120)
                anchors.fill: parent
                problems: window.problemsModel
                fixFor: window.problemFix
                onGoToRequested: function(key) { window.goToProblem(key) }
                onFixRequested: function(key) { window.fixProblem(key) }
            }
        }
        // Downloads and writes with their progress and outcome: at the bottom
        // beside the Log, opened by a Download or a Write, closed only by hand.
        KDDW.DockWidget {
            id: transfersDock
            uniqueName: "telemetry.transfers"
            title: workspaceViews.titleFor("transfers")
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(300, 120)
                anchors.fill: parent
                color: Theme.surfaceWindow
                DeviceTransfersPanel {
                    anchors.fill: parent
                    fill: true
                    reducedMotion: window.reducedMotion
                    transfers: fileTransfers
                    onShowInFolderRequested: function(localPath) { window.showInFolder(localPath) }
                }
            }
        }
        // The opened files, one tab each: made on the first Open, beside the
        // Watchlist, where a table has room.
        KDDW.DockWidget {
            id: viewerDock
            uniqueName: "telemetry.viewer"
            title: workspaceViews.titleFor("viewer")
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
                                // An arrow up while the copy is written to the device.
                                readonly property bool writing: fileTransfers.activeCount >= 0 && !!content
                                                                && fileTransfers.uploading(content.localFile)
                                // The device's version opened after a conflict, told apart from the copy.
                                readonly property var version: !!content ? window.deviceVersions[content.localFile] : undefined
                                readonly property string shownName: version ? version.name : name
                                text: writing ? qsTr("%1 ↑").arg(shownName) : unsaved ? qsTr("%1 ●").arg(shownName) : shownName
                                Accessible.name: writing ? qsTr("%1, being written to the device").arg(shownName)
                                               : unsaved ? qsTr("%1, not saved").arg(shownName) : shownName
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
                                    onClicked: window.closeViewerTab(viewerTab.index)
                                }
                                TapHandler {
                                    acceptedButtons: Qt.RightButton
                                    onTapped: function(point) {
                                        viewerTabs.currentIndex = viewerTab.index
                                        tabMenu.row = viewerTab.index
                                        tabMenu.popup(viewerTab, point.position.x, point.position.y)
                                    }
                                }
                                // The same menu from the keyboard: the Menu key or Shift+F10.
                                Keys.onPressed: function(event) {
                                    if (event.key === Qt.Key_Menu
                                            || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                                        tabMenu.row = viewerTab.index
                                        tabMenu.popup(viewerTab, 0, viewerTab.height)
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
                                    onTapped: window.closeViewerTab(viewerTab.index)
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
                                required property int index
                                // Editing's actions are on the window's toolbar, the
                                // file's in its tab's menu (a right click, or the Menu key).
                                editToolsShown: false
                                menuButtonShown: false
                                // Its device is the one connected: a copy of another
                                // device's file is not read again from this one.
                                deviceConnected: deviceFiles.available && window.ofConnectedDevice(content.localFile)
                                reloadable: deviceConnected && content.devicePath.length > 0
                                readOnlyNote: window.readOnlyNote(content)
                                onReloadRequested: window.reopenDeviceFile(content.devicePath)
                                onCancelRequested: window.closeViewerTab(index)
                                onOpenExternallyRequested: function(localFile) {
                                    Qt.openUrlExternally(fileTransfers.urlOfLocalFile(localFile))
                                }
                                onShowInFolderRequested: function(localFile) { window.showInFolder(localFile) }
                                onCloseRequested: window.closeViewerTab(index)
                                // Open with ▸ Another program: once read, handed over.
                                onReadyChanged: if (ready && window.takeExternal(content.localFile))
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
        }
        // Measure: one Explorer stack, a central Plot/Trend/Viewer, Details on
        // the right and one shared Watchlist/diagnostics strip below them.
        Component.onCompleted: {
            docks.addDockWidget(plotDock, KDDW.KDDockWidgets.Location_OnLeft)
            // Split the work area vertically before adding its right column.
            // The global left insertion then leaves the Explorer full height.
            docks.addDockWidget(watchDock, KDDW.KDDockWidgets.Location_OnBottom, plotDock, Qt.size(700, 240))
            docks.addDockWidget(treeDock, KDDW.KDDockWidgets.Location_OnLeft, null, Qt.size(300, 700))
            docks.addDockWidget(endpointDock, KDDW.KDDockWidgets.Location_OnRight, plotDock, Qt.size(300, 500))
            treeDock.addDockWidgetAsTab(filesDock)
            treeDock.setAsCurrentTab()
            plotDock.addDockWidgetAsTab(trendDock)
            plotDock.addDockWidgetAsTab(viewerDock)
            for (const extra of window.extraPlots)
                plotDock.addDockWidgetAsTab(extra)
            plotDock.setAsCurrentTab()
            viewerDock.close()
            for (const extra of window.extraPlots)
                extra.close()
            endpointDock.addDockWidgetAsTab(batchDock)
            endpointDock.addDockWidgetAsTab(compareDock)
            endpointDock.addDockWidgetAsTab(exampleDock)
            // These are tabs of Watchlist, not a second bottom row. Hidden
            // tabs keep their places for explicit View/status activation.
            watchDock.addDockWidgetAsTab(problemsDock)
            watchDock.addDockWidgetAsTab(transfersDock)
            watchDock.addDockWidgetAsTab(logDock)
            endpointDock.setAsCurrentTab()
            batchDock.close()
            compareDock.close()
            exampleDock.close()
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

    function togglePolling() {
        workspaceActions.pollWatchAction.trigger()
    }
    function togglePanel(dock, item) {
        if (dock.isOpen) dock.close()
        else showDock(dock)
        item.checked = Qt.binding(function() { return dock.isOpen })
    }

    // The Log (App's LogModel): connection events and operation results,
    // newest first, bounded; a problem is an error there. What is wrong now
    // is Problems', which the status bar counts.
    readonly property var problemsModel: sessionProblems
    readonly property int errorCount: window.problemsModel.errorCount
    function logEvent(text, problem, source) {
        eventLog.append(problem ? 2 : 0, source || "", text)
    }
    // Every write, Command and Service as one line naming what it acted on
    // (LG-1): the provider tells its target and its outcome's kind, which
    // alone makes the line an error, a warning or neither; the Log shows a
    // pending one only past its threshold and puts the outcome in its place.
    Connections {
        target: device
        function onOperationOutcome(outcome) { eventLog.record(outcome) }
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
        log: eventLog
        presentation: projectPresentation
        deviceTitle: window.deviceTitle
    }
    function showDock(dock) {
        return workspaceViews.showDock(dock)
    }

    // Problems: shown where it is docked, its list given the keyboard.
    function showProblems() {
        showDock(problemsDock)
        // Dock activation restores its previous focus on the next turn.
        // Choose the Problems list after that restoration has completed.
        Qt.callLater(function() { if (problemsDock.isOpen) problemsPanel.focusList() })
    }
    // What a problem offers to fix it, by its key.
    function problemFix(key) {
        if (key === "session.connection")
            return connectionController.recoveryPending ? qsTr("Reconnect") : ""
        if (key.startsWith("transfer:")) {
            // Invokable row lookups have no notifier; follow the model's changes.
            const revision = window.transferRevision
            return transferRowOf(key.substring(9)) >= 0 ? qsTr("Retry") : ""
        }
        return ""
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
        } else if (key === "workspace.layout" || key === "project.restore") {
            showDock(logDock)
        } else if (key === "project.alone") {
            showDock(filesDock)
        } else if (key.startsWith("transfer:")) {
            showDock(transfersDock)
        }
    }
    function fixProblem(key) {
        if (key === "session.connection") {
            connectionController.retry()
        } else if (key.startsWith("transfer:")) {
            const row = transferRowOf(key.substring(9))
            if (row >= 0 && fileTransfers.retry(row))
                showDock(transfersDock)
        }
    }
    // A stable job id, independent of row removal and shared destination paths.
    property int transferRevision: 0
    function transferRowOf(id) {
        const row = fileTransfers.rowOfId(id)
        return row >= 0 && fileTransfers.stateAt(row) === 4 ? row : -1
    }
    // Transfers' adapter: a failed transfer is an error until it is done
    // again well, or its row is cleared.
    Connections {
        target: fileTransfers
        function onFinished(row, state, result) {
            const id = fileTransfers.idAt(row)
            if (id.length === 0)
                return
            const local = fileTransfers.localFileAt(row)
            window.copiesChanged(local)
            const key = "transfer:" + id
            if (state === 4)
                window.problemsModel.raise(key, 2, qsTr("Transfers"),
                               qsTr("%1: %2").arg(local.substring(local.lastIndexOf("/") + 1)).arg(result))
            else if (state === 2 || state === 6)
                window.problemsModel.resolve(key)
        }
        function onDataChanged() { ++window.transferRevision }
        function onRowsInserted() { ++window.transferRevision }
        function onRowsRemoved() {
            ++window.transferRevision
            const keys = window.problemsModel.keys("transfer:")
            for (const key of keys)
                if (fileTransfers.rowOfId(key.substring(9)) < 0)
                    window.problemsModel.resolve(key)
        }
    }
    FileDialog {
        id: saveLogDialog
        objectName: "saveLogDialog"
        property string capturedText: ""
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Text files (*.txt)"), qsTr("All files (*)")]
        defaultSuffix: "txt"
        onAccepted: {
            const why = eventLog.saveText(fileTransfers.localFileOf(selectedFile), capturedText)
            if (why.length > 0)
                window.logEvent(why, true, qsTr("Log"))
        }
    }
    // Ctrl+K: the Device tree comes forward with its search focused.
    function findEndpoint() {
        showDock(treeDock)
        treePanel.find()
    }

    property bool projectChanging: false
    property var afterProjectOpened: null
    // The continuation starts polling: the project, new or opened, takes the
    // Fields already chosen instead of its saved Watchlist.
    property bool afterProjectKeepsWatch: false
    function startRecordedWatch(polling) {
        if (watchRecording.busy || projectChanging) return
        if (watchRecording.hasUnsavedTerminal) {
            unsavedRecording.open()
            return
        }
        if (!requireProject(function() { window.startRecordedWatch(polling) }, true)) return
        if (!watchRecording.begin(polling)) projectProblem(watchRecording.error)
    }
    function stopRecordedWatch() {
        if (watchRecording.busy) watchRecording.stop()
        else device.stopWatch()
    }
    Connections {
        target: watchRecording
        function onChanged() {
            if (watchRecording.error.length > 0)
                window.problemsModel.raise("recording.storage", 2, qsTr("History"), watchRecording.error)
            else window.problemsModel.resolve("recording.storage")
        }
        function onFinished(databasePath) {
            projectFiles.refresh()
            if (window.closingAfterRecording) {
                window.closingAfterRecording = false
                Qt.callLater(window.close)
            }
        }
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
        if (projectChanging) return false
        if (projectImport.active || fileTransfers.activeCount > 0 || connection.busy || device.watchActive || device.busy || watchRecording.busy || projectCopy.active) {
            projectProblem(qsTr("Stop polling and wait for current operations and file transfers before changing the project."))
            return false
        }
        const finish = function() {
            // A modal edit decision can outlive the earlier idle check.
            if (projectImport.active || fileTransfers.activeCount > 0 || connection.busy || device.watchActive || device.busy || watchRecording.busy || projectCopy.active) {
                window.projectProblem(qsTr("Stop polling and wait for current operations and file transfers before changing the project."))
                return
            }
            if (project.active && !window.saveProjectThen(function() { window.activateProject(path, creating) })) return
            window.projectChanging = true
            const opened = creating ? project.create(path) : project.open(path)
            if (!opened) {
                window.projectChanging = false
                window.projectProblem(project.error)
                return
            }
            // Transfers were drained and edits resolved before publishing the
            // new storage root. A project change never reconnects or polls.
            while (openFiles.count > 0) openFiles.close(openFiles.count - 1)
            // The steps were the other project's: they go, said only when
            // there were any (UR-1).
            const lost = workspaceHistory.count > 0
            workspaceHistory.clear()
            if (lost)
                statusBar.say(qsTr("Opened %1. Earlier changes can no longer be undone.").arg(project.name))
            window.deviceVersions = ({})
            window.externalPending = ({})
            window.chosenDownloadFolder = ""
            const chosenWatch = window.afterProjectOpened !== null && window.afterProjectKeepsWatch
            Qt.callLater(function() { window.restoreProject(creating, chosenWatch) })
        }
        const names = openFiles.modifiedNames()
        if (names.length > 0)
            unsavedChanges.ask(names, function() { return openFiles.saveAll() },
                               function() { openFiles.discardAll() }, finish)
        else finish()
        return true
    }
    function saveProject() {
        return saveProjectThen(null)
    }
    // afterMissing: what to do once the project is closed without saving, when
    // its file turns out to be gone (the window close, a switch).
    function saveProjectThen(afterMissing) {
        if (!project.active) return true
        if (projectChanging || projectImport.active) return false
        if (project.fileMissing()) {
            projectMissing.ask(typeof afterMissing === "function" ? afterMissing : null)
            return false
        }
        const state = captureProjectState()
        if (!state)
            return false
        if (!workspaceState.save()) {
            projectProblem(workspaceState.error)
            return false
        }
        if (!project.saveState(state)) {
            projectProblem(project.error)
            return false
        }
        return true
    }
    // The open project's state as the window shows it, for Save and Save as;
    // null, with the problem shown, when it cannot be taken.
    function captureProjectState() {
        const state = Object.assign({}, project.state)
        const viewModes = ({})
        for (let i = 0; i < viewerPages.count; ++i) {
            const view = viewerPages.itemAt(i)
            if (!view || !view.content) continue
            const relative = project.relativePath(view.content.localFile)
            if (relative.length > 0)
                viewModes[relative] = view.mode
        }
        const presentation = projectPresentation.capture(viewModes)
        if (!presentation.watchlist || !presentation.openFiles) {
            projectProblem(projectPresentation.error)
            return null
        }
        Object.assign(state, presentation)
        state.recordingView = recordedTraces.capture()
        // The live Plot (LP-1f): the curves chosen, in order, and their looks.
        state.livePlot = device.watchTraces ? device.watchTraces.capture() : (project.state.livePlot || ({}))
        // Plot 2 to Plot 5 (LP-2), each its own curves; where each is, the layout keeps.
        state.livePlots = device.watchTraces ? extraPlots.map(dock => ({ number: dock.number,
            plot: dock.plotTraces ? dock.plotTraces.capture() : ({}) })) : (project.state.livePlots || [])
        state.filesExplorer = filesExplorer.state()
        // The Device tree's values (PV-2): off by default, and how often.
        state.devicePreviews = { values: treePanel.previewValues, intervalMs: treePanel.previewIntervalMs }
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
        if (projectImport.active || fileTransfers.activeCount > 0 || connection.busy || device.watchActive || device.busy || watchRecording.busy || projectCopy.active) {
            projectProblem(qsTr("Stop polling and wait for current operations and file transfers before changing the project."))
            return false
        }
        const ask = function() {
            newProjectDialog.showSaveAs(window.parentFolder(project.rootPath), qsTr("%1 copy").arg(project.name))
        }
        const names = openFiles.modifiedNames()
        if (names.length > 0)
            unsavedChanges.ask(names, function() { return openFiles.saveAll() },
                               function() { openFiles.discardAll() }, ask)
        else ask()
        return true
    }
    function copyProject(file, leaveRecordingsOut) {
        if (!project.active || projectChanging || projectImport.active || fileTransfers.activeCount > 0 || connection.busy || device.watchActive || device.busy || watchRecording.busy) {
            projectProblem(qsTr("Stop polling and wait for current operations and file transfers before changing the project."))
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
            treePanel.previewIntervalMs = Math.round(previews.intervalMs)
        treePanel.previewValues = previews.values === true
    }
    // The live Plot as a project saved it: its curves plotted again in their
    // order and colours, each waiting for its first reading if it has none.
    function restoreLivePlot(saved) {
        if (!device.watchTraces) return true
        return device.watchTraces.restore(saved && typeof saved === "object" ? saved : ({}))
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
        filesExplorer.restoreState(state.filesExplorer)
        restoreDevicePreviews(state.devicePreviews)
        if (!recordedTraces.restore(state.recordingView || ({})))
            projectProblem(recordedTraces.error)
        if (keepCurrentWatch === true) {
            // A new project adopts the Fields already chosen by its user. It
            // must not clear them in the middle of Start -> Choose project.
            if (connection.ready && !projectPresentation.adoptCurrentWatch()) {
                afterProjectOpened = null
                projectProblem(projectPresentation.error)
            }
        } else if (!projectPresentation.restore(window.withChosenWatch(state, chosenWatch === true)))
            projectProblem(projectPresentation.error)
        else if (![restoreLivePlot(state.livePlot), restoreExtraPlots(state.livePlots)].every(Boolean))
            projectProblem(qsTr("Some curves of the saved Plot could not be restored."))
        else if (Array.isArray(state.openFiles)) {
            for (const document of state.openFiles) {
                const local = project.filePath(document.path)
                if (local.length === 0) continue
                const row = openFiles.rowOf(local)
                if (row >= 0 && (document.viewMode === "hex" || document.viewMode === "text" || document.viewMode === "table")) {
                    Qt.callLater(function() {
                        const view = viewerPages.itemAt(openFiles.rowOf(local))
                        if (view) view.mode = document.viewMode
                    })
                }
            }
        }
        projectChanging = false
        const continuation = afterProjectOpened
        afterProjectOpened = null
        if (continuation) Qt.callLater(continuation)
    }
    // A project opened to start polling: its files come back, and the
    // Watchlist stays the one the user chose before it was asked for.
    function withChosenWatch(state, chosen) {
        if (!chosen || !connection.ready)
            return state
        const live = projectPresentation.capture(({}))
        return live.watchlist ? Object.assign({}, state, { watchlist: live.watchlist }) : state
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
    // Close project: the window as without one. Its documents close and its
    // Watchlist, Plot and history go with it; a connected device stays.
    // withoutSaving: its file is gone (Project file missing). after: what
    // waited for the project to close.
    function closeProject(withoutSaving, after) {
        if (!project.active || projectChanging) return false
        if (projectImport.active || fileTransfers.activeCount > 0 || connection.busy || device.watchActive || device.busy || watchRecording.busy || projectCopy.active) {
            projectProblem(qsTr("Stop polling and wait for current operations and file transfers before changing the project."))
            return false
        }
        const finish = function() {
            if (projectImport.active || fileTransfers.activeCount > 0 || connection.busy || device.watchActive || device.busy || watchRecording.busy || projectCopy.active) {
                window.projectProblem(qsTr("Stop polling and wait for current operations and file transfers before changing the project."))
                return
            }
            if (withoutSaving !== true && !window.saveProjectThen(function() { window.closeProject(true, after) })) return
            window.projectChanging = true
            while (openFiles.count > 0) openFiles.close(openFiles.count - 1)
            window.deviceVersions = ({})
            window.externalPending = ({})
            window.chosenDownloadFolder = ""
            project.close()
            device.clearWatch()
            restoreLivePlot(({}))
            restoreExtraPlots([])
            restoreDevicePreviews(({}))
            filesExplorer.restoreState(({}))
            window.projectConnection = null
            window.projectChanging = false
            if (typeof after === "function") Qt.callLater(after)
        }
        const names = openFiles.modifiedNames()
        if (names.length > 0)
            unsavedChanges.ask(names, function() { return openFiles.saveAll() },
                               function() { openFiles.discardAll() }, finish)
        else finish()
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
        onCreateRequested: function(file) {
            newProjectDialog.close()
            window.activateProject(file, true)
        }
        onCopyRequested: function(file, leaveRecordingsOut) {
            newProjectDialog.close()
            window.copyProject(file, leaveRecordingsOut)
        }
        onOpenRequested: function(path) { window.openProject(path) }
        onRejected: window.afterProjectOpened = null
    }
    FileDialog {
        id: openProjectDialog
        objectName: "openProjectDialog"
        title: qsTr("Open project")
        acceptLabel: qsTr("Open")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Telemetry project (*.tproj)"), qsTr("Older Telemetry project (project.json)")]
        onAccepted: window.openProject(fileTransfers.localFileOf(selectedFile))
        onRejected: window.afterProjectOpened = null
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
        onRejected: window.afterProjectOpened = null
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
            }
        }
        footer: DialogButtonBox {
            Button { text: qsTr("New project…"); onClicked: window.chooseProject(true) }
            Button { text: qsTr("Open project…"); onClicked: window.chooseProject(false) }
            Button { text: qsTr("Cancel"); onClicked: { window.afterProjectOpened = null; projectRequired.close() } }
        }
        onAboutToShow: recentProjects.check()
        onRejected: window.afterProjectOpened = null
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
        onRejected: window.afterProjectOpened = null
    }
    // The open project's file was renamed, moved or deleted: it cannot be
    // saved where it was, and saving never makes it again.
    Dialog {
        id: projectMissing
        objectName: "projectMissingDialog"
        property var after: null
        readonly property string fileName: project.file.substring(project.file.lastIndexOf("/") + 1)
        function ask(continuation) {
            after = continuation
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
                    window.closeProject(true, after)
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
            window.afterProjectOpened = null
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
    // Device copies, byte references and conflict versions share the active
    // project's device folder. There is no executable/app-data/temp fallback.
    function deviceFolder() {
        if (!project.active) return ""
        const root = project.filePath("devices")
        const folder = root.length > 0 ? fileTransfers.deviceFolder(root, deviceFolderLabel(), openFiles) : ""
        // Made or renamed just now: the Device tree compares its copies there.
        if (deviceFiles.available)
            deviceFiles.copyFolder = folder
        return folder
    }
    // The name the device's folder takes without an identity.
    function deviceFolderLabel() {
        const name = connectionController.activeFolderName
        return "/" + (name.length > 0 ? name : qsTr("Unnamed device"))
    }
    // The connected device's folder as it is - nothing made or renamed - for
    // the Device tree's marks (FL-1e) and the descriptor's check (FL-1f).
    function updateCopyFolder() {
        deviceFiles.copyFolder = project.active && deviceFiles.available
            ? fileTransfers.deviceFolderFound(project.filePath("devices"), deviceFolderLabel()) : ""
    }
    // Whether a copy in the project is one of the connected device's files.
    function ofConnectedDevice(localFile) {
        const folder = String(deviceFiles.copyFolder).replace(/\\/g, "/")
        if (!deviceFiles.available || folder.length === 0 || !localFile)
            return false
        return String(localFile).replace(/\\/g, "/").toLowerCase().startsWith(folder.toLowerCase() + "/")
    }
    // After "Read-only · " in a viewer's state line: why, in a few words.
    function readOnlyNote(content) {
        if (!content || content.readOnlyReason.length === 0)
            return ""
        if (content.devicePath === "/telemetry/descriptor.bin")
            return qsTr("made by the device's firmware")
        if (content.devicePath === "/telemetry/identity.bin")
            return qsTr("holds the device's name")
        return qsTr("one of the connection's own files")
    }
    // A copy saved, read again or written: the trees mark it again.
    function copiesChanged(localFile) {
        projectFiles.refreshDeviceState(localFile)
        deviceFiles.refreshCopies()
    }
    Connections {
        target: openFiles
        function onFileSaved(localFile) { window.copiesChanged(localFile) }
    }
    // FL-1f: the device's firmware changed since the project's copy of its
    // descriptor was read. That copy is kept as a device version, once for
    // each fingerprint, and the Log says so; the copy itself stays until the
    // device's file is read again, its viewer saying it is not the connected
    // device's. Once a connection.
    property string descriptorCheckedIn: ""
    function checkDescriptorCopy() {
        if (!project.active || !connection.ready) {
            descriptorCheckedIn = ""
            return
        }
        const folder = deviceFiles.copyFolder
        if (folder.length === 0 || descriptorCheckedIn === folder)
            return
        descriptorCheckedIn = folder
        const stamp = Qt.formatDateTime(new Date(), "yyyy-MM-dd HH-mm-ss")  // untranslated: a folder name, made the same in every language
        const other = fileTransfers.keepOtherDescriptor(folder, folder + "/" + qsTr("device versions") + "/" + stamp)
        if (other.copy === undefined)
            return
        const start = function(fingerprint) { return String(fingerprint).substring(2, 6).toLowerCase() }
        if (other.problem !== undefined)
            window.logEvent(qsTr("The project's descriptor is not the connected device's (%1… against %2…), and could not be kept as a device version: %3")
                            .arg(start(other.copy)).arg(start(other.connected)).arg(other.problem), true, qsTr("Files"))
        else
            window.logEvent(qsTr("The project's descriptor is not the connected device's (%1… against %2…): the firmware changed. It is kept as a device version in %3.")
                            .arg(start(other.copy)).arg(start(other.connected))
                            .arg(project.relativePath(other.version)), false, qsTr("Files"))
        window.copiesChanged(other.version || "")
    }
    Connections {
        target: connection
        function onStateChanged() {
            window.updateCopyFolder()
            window.checkDescriptorCopy()
        }
        function onIdentityChanged() {
            window.updateCopyFolder()
            window.checkDescriptorCopy()
        }
    }
    Connections {
        target: deviceFiles
        function onStateChanged() { window.updateCopyFolder() }
    }
    Connections {
        target: project
        function onStateChanged() {
            window.updateCopyFolder()
            window.checkDescriptorCopy()
        }
    }
    // Whether anything was ever downloaded, beside the program or in the
    // fallback folder; nothing is made to find out.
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
    // under their device paths; a place chosen once is offered again.
    property url chosenDownloadFolder
    function downloadFolder() {
        return chosenDownloadFolder.toString().length > 0 ? chosenDownloadFolder
                                                          : fileTransfers.urlOfLocalFile(deviceFolder())
    }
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
    property var externalPending: ({})
    function openDeviceFile(file) {
        openDeviceFileAs(file, "")
    }
    // `replace` is true once the user chose to read over a saved copy.
    function openDeviceFileAs(file, view, replace) {
        if (!requireProject(function() {
            const current = deviceFiles.fileAt(deviceFiles.indexOfPath(file.path))
            if (current.path !== undefined) window.openDeviceFileAs(current, view)
        })) return
        const local = fileTransfers.localPathFor(deviceFolder(), file.path)
        // Read again over a tab with edits not saved: asked first.
        const open = openFiles.rowOf(local)
        const viewer = open >= 0 ? viewerPages.itemAt(open) : null
        if (viewer && viewer.content.modified) {
            const name = file.path.substring(file.path.lastIndexOf("/") + 1)
            unsavedChanges.ask([name], function() { return viewer.content.save() },
                               function() { viewer.content.discard() },
                               function() { window.openDeviceFileAs(file, view) })
            return
        }
        // Reading replaces the project's copy: asked first when it was saved
        // differently from the device's bytes as read, or those are not known.
        if (replace !== true && local.length > 0) {
            const copy = fileTransfers.copyState(local, file.path)
            if (replaceCopy.needed(copy)) {
                replaceCopy.ask(file, view, copy)
                return
            }
        }
        if (view === "external")
            externalPending[local] = true
        if (local.length === 0 || fileTransfers.openIn(openFiles, file.path, file.fileIndex, file.size, local,
                                                       deviceFolder()) < 0)
            return
        const row = openFiles.rowOf(local)
        showViewerTab(row)
        if (view === "table" || view === "text" || view === "hex") {
            const viewer = viewerPages.itemAt(row)
            if (viewer)
                viewer.mode = view
        }
    }
    ReplaceCopyDialog {
        id: replaceCopy
        onOpenDeviceVersionRequested: function(file) { window.openDeviceVersion(file.path) }
        onReplaceRequested: function(file, view) {
            const current = deviceFiles.fileAt(deviceFiles.indexOfPath(file.path))
            if (current.path !== undefined)
                window.openDeviceFileAs(current, view, true)
        }
    }
    // Whether the viewer's copy is being written to the device.
    function uploading(viewer) {
        return fileTransfers.activeCount >= 0 && !!viewer && !!viewer.content
               && fileTransfers.uploading(viewer.content.localFile)
    }
    // The device's present version of a file, after a write found it changed:
    // read into a tab of its own, apart from the copy and its edits.
    function openDeviceVersion(devicePath) {
        const file = deviceFiles.fileAt(deviceFiles.indexOfPath(devicePath))
        if (file.path === undefined)
            return
        const stamp = Qt.formatDateTime(new Date(), "yyyy-MM-dd HH-mm-ss")  // untranslated: a folder name, made the same in every language
        const local = fileTransfers.localPathFor(deviceFolder() + "/" + qsTr("device versions") + "/" + stamp,
                                                 devicePath)
        if (local.length === 0 || fileTransfers.openIn(openFiles, devicePath, file.fileIndex, file.size, local) < 0)
            return
        const time = Qt.formatTime(new Date(), Locale.ShortFormat)
        const versions = deviceVersions
        versions[local] = {
            name: qsTr("%1 (device, %2)").arg(file.name).arg(time),
            tip: qsTr("The device's %1 as read today at %2").arg(devicePath).arg(time)
        }
        deviceVersions = versions
        showViewerTab(openFiles.rowOf(local))
    }
    // The device's versions opened after a conflict: their tabs' names.
    property var deviceVersions: ({})
    function takeExternal(localFile) {
        if (!externalPending[localFile])
            return false
        delete externalPending[localFile]
        return true
    }
    function showViewerTab(row) {
        viewerTabs.currentIndex = row
        showDock(viewerDock)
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
        unsavedChanges.ask(names, function() {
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
                openFiles.close(row)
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
    function prepareWindowClose(shouldSaveLayout) {
        commandPalette.dismiss()
        if (window.quitting)
            return true
        if (projectChanging || closeDecisionPending || closingAfterImport || closingAfterRecording || closingAfterCopy) return false
        if (watchRecording.hasUnsavedTerminal) {
            unsavedRecording.open()
            return false
        }
        if (projectImport.active) {
            window.closingAfterImport = true
            projectImport.cancel()
            return false
        }
        // A copy being saved stops first, and leaves nothing.
        if (projectCopy.active) {
            window.closingAfterCopy = true
            projectCopy.cancel()
            return false
        }
        const persist = function() {
            return project.active ? window.saveProjectThen(function() { window.close() })
                                  : !shouldSaveLayout || workspaceState.save()
        }
        const finishRecording = function() {
            if (!watchRecording.busy) return true
            window.closingAfterRecording = true
            watchRecording.stop()
            return false
        }
        const names = openFiles.modifiedNames()
        if (names.length === 0) {
            if (!persist()) return false
            if (!finishRecording()) return false
            window.quitting = true
            return true
        }
        closeDecisionPending = true
        unsavedChanges.ask(names, function() { return openFiles.saveAll() }, function() { openFiles.discardAll() },
                           function() {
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
        onRejected: window.closeDecisionPending = false
    }
    Dialog {
        id: unsavedRecording
        objectName: "unsavedRecordingDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(window.width - 2 * Type.groupSpacing, 560)
        modal: true
        title: qsTr("History could not be saved")
        standardButtons: Dialog.Cancel
        ColumnLayout {
            width: parent.width
            spacing: Type.spacing
            Label {
                Layout.fillWidth: true
                text: watchRecording.error
                wrapMode: Text.Wrap
                color: Theme.textPrimary
            }
            Button {
                text: qsTr("Copy unsaved response")
                enabled: watchRecording.hasUnsavedTerminal
                onClicked: Clipboard.setText(watchRecording.unsavedTerminalJson())
            }
            Button {
                text: qsTr("Discard unsaved response")
                enabled: watchRecording.hasUnsavedTerminal && !watchRecording.busy
                onClicked: if (watchRecording.discardUnsavedTerminal()) unsavedRecording.close()
            }
        }
    }
    function currentViewer() {
        // count read here so a binding calling this follows the pages too.
        return openFiles.count > 0 && viewerPages.count > 0 ? viewerPages.itemAt(viewerTabs.currentIndex) : null
    }
    // The file the toolbar, File › Save and the Edit menu act on: the Viewer's
    // tab in front, while the Viewer is open.
    readonly property var frontViewer: viewerDock.isOpen ? currentViewer() : null
    // Read again from the device: the same device file read again, by its path.
    function reopenDeviceFile(devicePath) {
        const file = deviceFiles.fileAt(deviceFiles.indexOfPath(devicePath))
        if (file.path !== undefined)
            openDeviceFile(file)
    }
    function showInFolder(localPath) {
        const path = String(localPath).replace(/\\/g, "/")
        Qt.openUrlExternally(fileTransfers.urlOfLocalFile(path.substring(0, path.lastIndexOf("/"))))
    }
    // The Viewer's tabs from the keyboard: close, next, previous; the file's
    // own keys only while the Viewer has the keyboard.
    Shortcut {
        sequence: "Ctrl+W"
        enabled: viewerDock.isOpen && openFiles.count > 0
        onActivated: window.closeViewerTab(viewerTabs.currentIndex)
    }
    Shortcut {
        sequence: "Ctrl+Shift+W"
        enabled: viewerDock.isOpen && openFiles.count > 0
        onActivated: window.closeAllViewerTabs()
    }
    Shortcut {
        sequence: "Ctrl+R"
        enabled: !!window.currentViewer() && window.currentViewer().activeFocus && window.currentViewer().reloadable
        onActivated: window.currentViewer().askReload()
    }
    // Ctrl+S saves the file in front from anywhere in the window; inside the
    // Viewer its own Ctrl+S does, so the two are never both on. The Device
    // files list keeps Ctrl+S for Download.
    Shortcut {
        sequences: [StandardKey.Save]
        enabled: !!window.frontViewer && !window.frontViewer.activeFocus && window.frontViewer.content.modified
        onActivated: window.frontViewer.save()
    }
    Shortcut {
        sequence: "Ctrl+Shift+S"
        enabled: !!window.currentViewer() && window.currentViewer().activeFocus && window.currentViewer().ready
        onActivated: window.currentViewer().saveCopy()
    }
    Shortcut {
        sequence: "Alt+Shift+C"
        enabled: !!window.currentViewer() && window.currentViewer().activeFocus
        onActivated: Clipboard.setText(window.currentViewer().shownPath)
    }
    Shortcut {
        sequence: "Alt+Shift+R"
        enabled: !!window.currentViewer() && window.currentViewer().activeFocus && window.currentViewer().ready
        onActivated: window.showInFolder(window.currentViewer().content.localFile)
    }
    // A Viewer tab's menu: the closes first, as in an editor, then the file.
    Menu {
        id: tabMenu
        objectName: "viewerTabMenu"
        property int row: -1
        // Opened from a tab, the menu takes that tab as its parent; it goes
        // back to its own as it hides, so a tab closed from it leaves it no
        // parent that is gone (that crashed the next opening).
        property Item homeParent: null
        Component.onCompleted: homeParent = parent
        onAboutToHide: parent = homeParent
        readonly property var viewer: row >= 0 && row < openFiles.count ? viewerPages.itemAt(row) : null
        MenuItem {
            objectName: "viewerTabMenuClose"
            text: qsTr("&Close\tCtrl+W")
            onTriggered: window.closeViewerTab(tabMenu.row)
        }
        MenuItem {
            objectName: "viewerTabMenuCloseOthers"
            text: qsTr("Close &others") + (openFiles.count > 1 ? "" : qsTr(" (only one tab)"))
            enabled: openFiles.count > 1
            onTriggered: window.closeOtherViewerTabs(tabMenu.row)
        }
        MenuItem {
            objectName: "viewerTabMenuCloseRight"
            text: qsTr("Close tabs to the righ&t") + (tabMenu.row < openFiles.count - 1 ? "" : qsTr(" (none to the right)"))
            enabled: tabMenu.row < openFiles.count - 1
            onTriggered: window.closeViewerTabsRightOf(tabMenu.row)
        }
        MenuItem {
            objectName: "viewerTabMenuCloseAll"
            text: qsTr("Close &all\tCtrl+Shift+W")
            onTriggered: window.closeAllViewerTabs()
        }
        MenuSeparator {}
        MenuItem {
            objectName: "viewerTabMenuReload"
            // A device's file only: a file of the project alone has no device to read.
            visible: !!tabMenu.viewer && tabMenu.viewer.content.devicePath.length > 0
            height: visible ? implicitHeight : 0
            text: qsTr("&Read again from the device%1\tCtrl+R").arg(tabMenu.viewer && tabMenu.viewer.reloadable ? "" : qsTr(" (not connected)"))
            enabled: !!tabMenu.viewer && tabMenu.viewer.reloadable && !window.uploading(tabMenu.viewer)
            onTriggered: tabMenu.viewer.askReload()
        }
        MenuSeparator {}
        // The edits' actions, while there are edits.
        MenuItem {
            objectName: "viewerTabMenuWrite"
            visible: !!tabMenu.viewer && tabMenu.viewer.content.devicePath.length > 0
            height: visible ? implicitHeight : 0
            text: qsTr("&Write to the device…")
            enabled: !!tabMenu.viewer && !window.uploading(tabMenu.viewer)
                     && deviceWriter.blocked(tabMenu.viewer).length === 0
            onTriggered: deviceWriter.ask(tabMenu.viewer)
        }
        MenuItem {
            objectName: "viewerTabMenuRestore"
            visible: !!tabMenu.viewer && tabMenu.viewer.restorable
            height: visible ? implicitHeight : 0
            enabled: !window.uploading(tabMenu.viewer)
            text: qsTr("Restore the &device's version…")
            onTriggered: tabMenu.viewer.askRestore()
        }
        MenuItem {
            objectName: "viewerTabMenuDiscard"
            visible: !!tabMenu.viewer && tabMenu.viewer.content.modified
            height: visible ? implicitHeight : 0
            enabled: !window.uploading(tabMenu.viewer)
            text: qsTr("&Discard the changes…")
            onTriggered: tabMenu.viewer.askDiscard()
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
            onTriggered: window.showInFolder(tabMenu.viewer.content.localFile)
        }
        MenuItem {
            objectName: "viewerTabMenuExternal"
            text: qsTr("Open in another pro&gram")
            enabled: !!tabMenu.viewer && tabMenu.viewer.ready
            onTriggered: Qt.openUrlExternally(fileTransfers.urlOfLocalFile(tabMenu.viewer.content.localFile))
        }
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
            else projectProblem(recordedTraces.error)
            return -1
        }
        // Activating a file already open must focus its existing draft, never
        // reload disk bytes over unsaved edits.
        // A copy of a device's file is that file, as when opened from the
        // device: its record names the device's path.
        const existing = openFiles.rowOf(localFile)
        const row = existing >= 0 ? existing : openFiles.open(localFile, fileTransfers.devicePathOf(localFile))
        showViewerTab(row)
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
        onActivated: viewerTabs.currentIndex = (viewerTabs.currentIndex + 1) % openFiles.count
    }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: viewerDock.isOpen && openFiles.count > 1
        onActivated: viewerTabs.currentIndex = (viewerTabs.currentIndex + openFiles.count - 1) % openFiles.count
    }
    FileDialog {
        id: saveFileDialog
        property var pending: null
        title: qsTr("Download a device file")
        fileMode: FileDialog.SaveFile
        onAccepted: {
            const local = fileTransfers.localFileOf(selectedFile)
            if (pending && local.length > 0 && fileTransfers.download(pending.path, pending.fileIndex,
                                                                     pending.size, local) >= 0) {
                window.chosenDownloadFolder = fileTransfers.urlOfLocalFile(local.substring(0, local.lastIndexOf("/")))
                window.showPanelByName("transfers")
            }
            pending = null
        }
        onRejected: pending = null
    }
    FolderDialog {
        id: saveFolderDialog
        property var pending: []
        title: qsTr("Download %n device files into a folder", "", pending.length)
        onAccepted: {
            const folder = fileTransfers.localFileOf(selectedFolder)
            let queued = 0
            for (let i = 0; i < pending.length; ++i) {
                const local = fileTransfers.localPathFor(folder, pending[i].path)
                if (local.length > 0
                        && fileTransfers.download(pending[i].path, pending[i].fileIndex, pending[i].size, local) >= 0)
                    ++queued
            }
            window.chosenDownloadFolder = selectedFolder
            if (queued > 0)
                window.showPanelByName("transfers")
            pending = []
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
        return eventLog.newest()
    }
    // Open a panel by its role.
    function showPanelByName(name) {
        return workspaceViews.show(name)
    }
    // Layout checks: a state that differs from the default in every saved
    // aspect, so restoring nothing cannot pass.
    function prepareNonDefaultLayout() {
        showDock(compareDock)
        treeDock.isFloating = true
        trendDock.isFloating = true
        endpointDock.close()
        return compareDock.isOpen && treeDock.isOpen && treeDock.isFloating && trendDock.isOpen &&
               trendDock.isFloating && !endpointDock.isOpen
    }
    function layoutState() {
        return {
            restored: restartLayoutRestored,
            compare: compareDock.isOpen,
            tree: treeDock.isOpen,
            treeFloating: treeDock.isFloating,
            trend: trendDock.isOpen,
            trendFloating: trendDock.isFloating,
            endpoint: endpointDock.isOpen,
            watch: watchDock.isOpen
        }
    }
}
