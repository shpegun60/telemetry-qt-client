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
    property bool layoutReady: false
    signal openFileRequested()
    signal findRequested()
    signal problemsRequested()
    signal resetLayoutRequested()

    readonly property Action connectAction: Action {
        objectName: "commandConnect"
        text: commands.controller.recoveryPending ? qsTr("&Reconnect") : qsTr("&Connect")
        enabled: !commands.controller.linkBusy
                 && (commands.controller.recoveryPending || commands.controller.selectionProblem.length === 0)
        onTriggered: commands.controller.recoveryPending ? commands.controller.retry()
                                                        : commands.controller.connectSelected()
    }
    readonly property Action disconnectAction: Action {
        objectName: "commandDisconnect"
        text: qsTr("&Disconnect")
        enabled: commands.controller.linkBusy
        onTriggered: commands.session.disconnect()
    }
    readonly property Action openFileAction: Action {
        objectName: "commandOpenFile"
        text: qsTr("&Open file…")
        shortcut: StandardKey.Open
        onTriggered: commands.openFileRequested()
    }
    readonly property Action readWatchAction: Action {
        objectName: "commandReadWatch"
        text: qsTr("&Read all now")
        shortcut: "F5"
        enabled: commands.session.ready && commands.provider.watchCount > 0 && !commands.provider.watchActive
        onTriggered: commands.provider.refreshWatch()
    }
    readonly property Action pollWatchAction: Action {
        objectName: "commandPollWatch"
        text: commands.provider.watchActive ? qsTr("&Stop polling") : qsTr("&Start polling")
        shortcut: "Ctrl+F5"
        enabled: commands.session.ready && commands.provider.watchCount > 0
        onTriggered: commands.provider.watchActive ? commands.provider.stopWatch() : commands.provider.startWatch()
    }
    readonly property Action findAction: Action {
        objectName: "commandFindEndpoint"
        text: qsTr("&Find endpoint")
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
        text: qsTr("&Reset layout")
        enabled: commands.layoutReady
        onTriggered: commands.resetLayoutRequested()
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
    readonly property Action allowChangesAction: Action {
        objectName: "commandAllowChanges"
        text: qsTr("&Allow changes and calls")
        checkable: true
        checked: commands.provider.allowMutations
        enabled: commands.session.ready && !commands.provider.busy
        onTriggered: {
            commands.provider.allowMutations = checked
            checked = Qt.binding(function() { return commands.provider.allowMutations })
        }
    }
}
