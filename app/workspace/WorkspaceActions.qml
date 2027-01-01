// Shared window commands. Their owners still perform all device and file I/O. MIT.
import QtQuick
import QtQuick.Controls

QtObject {
    id: commands
    objectName: "workspaceActions"
    required property QtObject controller
    required property QtObject session
    required property QtObject provider
    required property QtObject zoom
    // View > Protocol terms in messages (S4-F): the program's setting.
    required property QtObject protocolTerms
    // View > New Plot (LP-2): the window opens the next Plot; whether one is free.
    property var newPlotHandler: null
    property bool newPlotAvailable: false
    required property QtObject workspace
    required property QtObject project
    // ProjectRecordings: Clear recordings; null where the host has none.
    property QtObject recordings: null
    // The window's UndoRouter (UR-1): Undo and Redo act on the history the
    // keys were in before the palette opened.
    required property QtObject router
    property var watchStartHandler: null
    property var watchStopHandler: null
    property bool watchOperationActive: false
    readonly property bool watchActive: provider.watch.active || watchOperationActive
    function startWatch(polling) {
        if (typeof watchStartHandler === "function") watchStartHandler(polling)
        else if (polling) provider.watch.start()
        else provider.watch.refresh()
    }
    function stopWatch() {
        if (typeof watchStopHandler === "function") watchStopHandler()
        else provider.watch.stop()
    }
    property bool projectBusy: false
    property bool layoutReady: false
    signal openFileRequested()
    signal findRequested()
    signal problemsRequested()
    signal resetLayoutRequested()
    signal perspectiveRequested(string key)
    signal newProjectRequested()
    signal openProjectRequested()
    signal saveProjectRequested()
    signal saveProjectAsRequested()
    signal closeProjectRequested()
    signal projectSettingsRequested()
    signal clearRecordingsRequested()
    signal ownProgramRequested()

    // Words of the user's in the text of a menu: an & in them is a letter
    // there, not the mark of a key.
    function literal(words) { return String(words).replace(/&/g, "&&") }
    // Why a command that needs an open project at rest is off.
    readonly property string projectReason: !project.active ? qsTr("Create or open a project first.")
                                                            : qsTr("Stop polling and wait for file transfers to finish.")

    // A palette borrows these same Actions. Keep their enabled, checked and
    // translated text on the Action, rather than copying a command's state.
    // step: what Undo or Redo would do, which is not what it is called. needs: how
    // many letters find it first, for it acts at once and cannot be taken back.
    readonly property var entries: [
        { key: "find", category: qsTr("Workspace"), action: findAction, reason: "" },
        { key: "undo", category: qsTr("Edit"), action: undoAction, shortcut: "Ctrl+Z", step: router.undoText, reason: router.undoReason },
        { key: "redo", category: qsTr("Edit"), action: redoAction, shortcut: "Ctrl+Y", step: router.redoText, reason: router.redoReason },
        { key: "openFile", category: qsTr("File"), action: openFileAction, reason: "" },
        { key: "newProject", category: qsTr("Project"), action: newProjectAction,
          reason: newProjectAction.enabled ? "" : qsTr("Stop polling and wait for file transfers to finish.") },
        { key: "openProject", category: qsTr("Project"), action: openProjectAction,
          reason: openProjectAction.enabled ? "" : qsTr("Stop polling and wait for file transfers to finish.") },
        { key: "saveProject", category: qsTr("Project"), action: saveProjectAction, needs: 2,
          reason: saveProjectAction.enabled ? "" : projectReason },
        { key: "saveProjectAs", category: qsTr("Project"), action: saveProjectAsAction,
          reason: saveProjectAsAction.enabled ? "" : projectReason },
        { key: "projectSettings", category: qsTr("Project"), action: projectSettingsAction,
          reason: projectSettingsAction.enabled ? "" : projectReason },
        { key: "clearRecordings", category: qsTr("Project"), action: clearRecordingsAction,
          reason: clearRecordingsAction.enabled ? "" : !commands.project.active
                  ? qsTr("Create or open a project first.") : qsTr("Wait for the current project operation to finish.") },
        { key: "closeProject", category: qsTr("Project"), action: closeProjectAction, needs: 3,
          reason: closeProjectAction.enabled ? "" : !commands.project.active ? qsTr("No project is open.")
                  : qsTr("Stop polling and wait for file transfers to finish.") },
        { key: "ownProgram", category: qsTr("Device"), action: ownProgramAction, reason: "" },
        { key: "problems", category: qsTr("Workspace"), action: problemsAction, reason: "" },
        { key: "connect", category: qsTr("Device"), action: connectAction,
          reason: connectAction.enabled ? "" : controller.linkBusy
                  ? qsTr("A connection is already active or opening.") : controller.selectionProblem },
        { key: "disconnect", category: qsTr("Device"), action: disconnectAction, needs: 3,
          reason: disconnectAction.enabled ? "" : controller.closing ? qsTr("The connection is closing.")
                  : qsTr("No device connection is open.") },
        { key: "readWatch", category: qsTr("Device"), action: readWatchAction,
          reason: readWatchAction.enabled ? "" : !session.ready
                  ? qsTr("Telemetry is not available on the current connection.") : provider.watch.count === 0
                  ? qsTr("Add a field to Watchlist first.") : provider.watch.active
                  ? qsTr("Stop polling first.") : qsTr("Wait for the current read to finish.") },
        { key: "pollWatch", category: qsTr("Device"), action: pollWatchAction, needs: 3,
          reason: pollWatchAction.enabled ? "" : !session.ready
                  ? qsTr("Telemetry is not available on the current connection.") : qsTr("Add a field to Watchlist first.") },
        { key: "resetLayout", category: qsTr("Perspective"), action: resetLayoutAction, needs: 3,
          reason: resetLayoutAction.enabled ? "" : qsTr("The workspace layout is still being prepared.") },
        { key: "measure", category: qsTr("Perspective"), action: measureAction,
          reason: measureAction.enabled ? "" : qsTr("The workspace layout is still being prepared.") },
        { key: "files", category: qsTr("Perspective"), action: filesAction,
          reason: filesAction.enabled ? "" : qsTr("The workspace layout is still being prepared.") },
        { key: "diagnose", category: qsTr("Perspective"), action: diagnoseAction,
          reason: diagnoseAction.enabled ? "" : qsTr("The workspace layout is still being prepared.") },
        { key: "zoomIn", category: qsTr("Workspace"), action: zoomInAction,
          reason: zoomInAction.enabled ? "" : qsTr("The maximum zoom level is already selected.") },
        { key: "zoomOut", category: qsTr("Workspace"), action: zoomOutAction,
          reason: zoomOutAction.enabled ? "" : qsTr("The minimum zoom level is already selected.") },
        { key: "resetZoom", category: qsTr("Workspace"), action: resetZoomAction,
          reason: resetZoomAction.enabled ? "" : qsTr("The zoom is already 100%.") },
        { key: "protocolTerms", category: qsTr("Workspace"), action: protocolTermsAction, reason: "" },
        { key: "newPlot", category: qsTr("Workspace"), action: newPlotAction,
          reason: newPlotAction.enabled ? "" : !layoutReady ? qsTr("The workspace layout is still being prepared.")
                  : qsTr("Plot 2 to Plot 5 are open. Close one to open another.") },
        { key: "allowChanges", category: qsTr("Device"), action: allowChangesAction, needs: 3,
          reason: allowChangesAction.enabled ? "" : !session.ready
                  ? qsTr("Telemetry is not available on the current connection.") : qsTr("Wait for the current operation to finish.") }
    ]

    // No shortcut of their own: the router answers Ctrl+Z, Ctrl+Y and
    // Ctrl+Shift+Z; an Action's would make the keys ambiguous.
    readonly property Action undoAction: Action {
        objectName: "commandUndo"
        text: commands.router.undoText.length > 0 ? qsTr("&Undo: %1").arg(commands.literal(commands.router.undoText)) : qsTr("&Undo")
        enabled: commands.router.canUndo
        onTriggered: commands.router.undo()
    }
    readonly property Action redoAction: Action {
        objectName: "commandRedo"
        text: commands.router.redoText.length > 0 ? qsTr("&Redo: %1").arg(commands.literal(commands.router.redoText)) : qsTr("&Redo")
        enabled: commands.router.canRedo
        onTriggered: commands.router.redo()
    }
    readonly property Action connectAction: Action {
        objectName: "commandConnect"
        text: commands.controller.reconnects ? qsTr("&Reconnect") : qsTr("&Connect")
        enabled: !commands.controller.linkBusy && commands.controller.selectionProblem.length === 0
        onTriggered: commands.controller.connectSelected()
    }
    readonly property Action disconnectAction: Action {
        objectName: "commandDisconnect"
        text: commands.controller.looking ? qsTr("Stop &looking for the device") : qsTr("&Disconnect")
        enabled: (commands.controller.linkBusy || commands.controller.looking) && !commands.controller.closing
        onTriggered: commands.controller.endConnection()
    }
    readonly property Action openFileAction: Action {
        objectName: "commandOpenFile"
        text: qsTr("&Open file…")
        shortcut: StandardKey.Open
        onTriggered: commands.openFileRequested()
    }
    readonly property Action newProjectAction: Action {
        objectName: "commandNewProject"
        text: qsTr("&New project…")
        shortcut: "Ctrl+Alt+N"
        enabled: !commands.projectBusy
        onTriggered: commands.newProjectRequested()
    }
    readonly property Action openProjectAction: Action {
        objectName: "commandOpenProject"
        text: qsTr("Open &project…")
        shortcut: "Ctrl+Alt+O"
        enabled: !commands.projectBusy
        onTriggered: commands.openProjectRequested()
    }
    readonly property Action saveProjectAction: Action {
        objectName: "commandSaveProject"
        text: qsTr("Sa&ve project")
        shortcut: "Ctrl+Alt+S"
        enabled: commands.project.active && !commands.projectBusy
        onTriggered: commands.saveProjectRequested()
    }
    readonly property Action saveProjectAsAction: Action {
        objectName: "commandSaveProjectAs"
        text: qsTr("Save project as…")
        enabled: commands.project.active && !commands.projectBusy
        onTriggered: commands.saveProjectAsRequested()
    }
    readonly property Action closeProjectAction: Action {
        objectName: "commandCloseProject"
        text: qsTr("Close pro&ject")
        enabled: commands.project.active && !commands.projectBusy
        onTriggered: commands.closeProjectRequested()
    }
    readonly property Action projectSettingsAction: Action {
        objectName: "commandProjectSettings"
        text: qsTr("Project &settings…")
        enabled: commands.project.active && !commands.projectBusy
        onTriggered: commands.projectSettingsRequested()
    }
    // Asks first, and while recording says why it cannot: it never stops one.
    readonly property Action clearRecordingsAction: Action {
        objectName: "commandClearRecordings"
        text: qsTr("Clear record&ings…")
        enabled: commands.project.active && !!commands.recordings && !commands.recordings.clearing
        onTriggered: commands.clearRecordingsRequested()
    }
    // A Qt program for this device, made outside the client: it needs neither a device nor a project.
    readonly property Action ownProgramAction: Action {
        objectName: "commandOwnProgram"
        text: qsTr("Your &own Qt program…")
        onTriggered: commands.ownProgramRequested()
    }
    readonly property Action readWatchAction: Action {
        objectName: "commandReadWatch"
        text: qsTr("&Read all now")
        shortcut: "F5"
        enabled: commands.session.ready && commands.provider.watch.count > 0 && !commands.watchActive
        onTriggered: commands.startWatch(false)
    }
    readonly property Action pollWatchAction: Action {
        objectName: "commandPollWatch"
        text: commands.watchActive ? qsTr("&Stop polling") : qsTr("&Start polling")
        shortcut: "Ctrl+F5"
        enabled: commands.watchActive || (commands.session.ready && commands.provider.watch.count > 0)
        onTriggered: commands.watchActive ? commands.stopWatch() : commands.startWatch(true)
    }
    readonly property Action findAction: Action {
        objectName: "commandFindEndpoint"
        text: qsTr("&Find in Device tree")
        shortcut: "Ctrl+K"
        onTriggered: commands.findRequested()
    }
    readonly property Action problemsAction: Action {
        objectName: "commandShowProblems"
        text: qsTr("Problems")
        shortcut: "Ctrl+Shift+M"
        onTriggered: commands.problemsRequested()
    }
    readonly property Action resetLayoutAction: Action {
        objectName: "commandResetLayout"
        text: qsTr("&Reset perspective")
        enabled: commands.layoutReady
        onTriggered: commands.resetLayoutRequested()
    }
    readonly property Action measureAction: Action {
        objectName: "commandMeasure"
        text: qsTr("&Measure")
        shortcut: "Ctrl+1"
        checkable: true
        checked: commands.workspace.currentKey === "measure"
        enabled: commands.workspace.ready
        onTriggered: {
            commands.perspectiveRequested("measure")
            checked = Qt.binding(function() { return commands.workspace.currentKey === "measure" })
        }
    }
    readonly property Action filesAction: Action {
        objectName: "commandFiles"
        text: qsTr("&Files")
        shortcut: "Ctrl+2"
        checkable: true
        checked: commands.workspace.currentKey === "files"
        enabled: commands.workspace.ready
        onTriggered: {
            commands.perspectiveRequested("files")
            checked = Qt.binding(function() { return commands.workspace.currentKey === "files" })
        }
    }
    readonly property Action diagnoseAction: Action {
        objectName: "commandDiagnose"
        text: qsTr("&Diagnose")
        shortcut: "Ctrl+3"
        checkable: true
        checked: commands.workspace.currentKey === "diagnose"
        enabled: commands.workspace.ready
        onTriggered: {
            commands.perspectiveRequested("diagnose")
            checked = Qt.binding(function() { return commands.workspace.currentKey === "diagnose" })
        }
    }

    readonly property Action zoomInAction: Action {
        objectName: "commandZoomIn"
        text: qsTr("Zoom &in")
        shortcut: StandardKey.ZoomIn
        enabled: commands.zoom.canZoomIn
        onTriggered: commands.zoom.zoomIn()
    }
    readonly property Action zoomOutAction: Action {
        objectName: "commandZoomOut"
        text: qsTr("Zoom &out")
        shortcut: StandardKey.ZoomOut
        enabled: commands.zoom.canZoomOut
        onTriggered: commands.zoom.zoomOut()
    }
    readonly property Action resetZoomAction: Action {
        objectName: "commandResetZoom"
        text: qsTr("&Reset zoom (%L1 %)").arg(commands.zoom.percent)
        shortcut: "Ctrl+0"
        enabled: commands.zoom.percent !== 100
        onTriggered: commands.zoom.reset()
    }
    // Every status said in plain words also names the protocol's term, as the
    // SDK and a trace name it: "the device did not answer in time [client
    // Timeout (7)]". For a developer; messages made from then on carry it.
    // Another Plot, its own curves on the Watchlist's readings (LP-2).
    readonly property Action newPlotAction: Action {
        objectName: "commandNewPlot"
        text: qsTr("New Pl&ot")
        enabled: commands.layoutReady && commands.newPlotAvailable
        onTriggered: if (commands.newPlotHandler) commands.newPlotHandler()
    }
    readonly property Action protocolTermsAction: Action {
        objectName: "commandProtocolTerms"
        text: qsTr("Protocol terms in &messages")
        checkable: true
        checked: commands.protocolTerms.on
        onTriggered: {
            commands.protocolTerms.on = checked
            checked = Qt.binding(function() { return commands.protocolTerms.on })
        }
    }
    readonly property Action allowChangesAction: Action {
        objectName: "commandAllowChanges"
        text: qsTr("&Allow changes and calls")
        checkable: true
        checked: commands.provider.details.allowMutations
        enabled: commands.session.ready && !commands.provider.details.busy
        onTriggered: {
            commands.provider.details.allowMutations = checked
            checked = Qt.binding(function() { return commands.provider.details.allowMutations })
        }
    }
}
