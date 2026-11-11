// Telemetry Client window: the header, the menus, and the reusable Telemetry UX
// panels in movable docks. The connection's state and actions live in
// connection/ConnectionController.qml. Design: doc/WINDOW_DESIGN.md. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryDark
import com.kdab.dockwidgets 2.0 as KDDW
import "connection"

ApplicationWindow {
    id: window
    width: 1360
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    title: connection.ready && activeText.length > 0 ? activeText + " — Telemetry Client" : "Telemetry Client"
    color: "#11151c"
    property bool restartLayoutRestored: false
    property bool layoutReady: false
    palette.window: "#11151c"
    palette.windowText: "#e8edf5"
    palette.base: "#17202b"
    palette.text: "#e8edf5"
    palette.button: "#233349"
    palette.buttonText: "#e8edf5"
    palette.highlight: "#215a68"
    palette.highlightedText: "#ffffff"
    palette.placeholderText: "#8597ab"
    palette.mid: "#647f9e"
    palette.midlight: "#2a3c52"
    palette.light: "#33475f"
    palette.dark: "#172331"
    palette.shadow: "#0b0f14"

    ConnectionController {
        id: connectionController
        onLogged: function(text, problem) { window.logEvent(text, problem) }
        onReleased: if (methodWindow.status === Loader.Ready) methodWindow.item.close()
    }

    header: ToolBar {
        background: Rectangle { color: "#1a2533" }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8
            ConnectionSelector {
                id: selector
                controller: connectionController
                Layout.preferredWidth: 300
            }
            HeaderButton {
                id: connectButton
                objectName: "connectButton"
                primary: !connectionController.linkBusy
                text: connection.connecting ? "Cancel" : connection.ready ? "Disconnect"
                    : connectionController.recoveryPending ? "Reconnect" : "Connect"
                enabled: connectionController.linkBusy || connectionController.recoveryPending
                         || connectionController.selectionProblem.length === 0
                ToolTip.visible: connectionController.recoveryPending && (hovered || visualFocus)
                ToolTip.text: connectionController.recoveryExplanation
                onClicked: {
                    if (connectionController.recoveryPending)
                        connectionController.retry()
                    else
                        connectionController.connectOrDisconnect()
                }
            }
            ConnectionChip {
                controller: connectionController
                panelOpen: selector.panelOpen
            }
            PollingChip { visible: device.watchActive }
            Item { Layout.fillWidth: true }
            HeaderButton {
                objectName: "allowChanges"
                text: device.allowMutations ? "Changes allowed · Lock" : "Read-only"
                enabled: connection.ready && !device.busy
                onClicked: device.allowMutations = !device.allowMutations
                background: Rectangle {
                    radius: 6
                    color: !parent.enabled ? "#1b2533" : device.allowMutations ? "#5a3d12" : "#2a3c52"
                    border.color: device.allowMutations ? "#e0a84a" : "#647f9e"
                }
                ToolTip.visible: hovered
                ToolTip.text: device.allowMutations ? "Writes, Commands and Services are allowed. Click to lock."
                                                    : "Click to allow writes, Commands and Services on this device."
            }
        }
    }

    menuBar: MenuBar {
        Menu {
            title: "&File"
            MenuItem {
                text: connectionController.recoveryPending ? "&Reconnect" : "&Connect"
                enabled: !connectionController.linkBusy
                         && (connectionController.recoveryPending || connectionController.selectionProblem.length === 0)
                onTriggered: connectionController.recoveryPending ? connectionController.retry()
                                                                  : connectionController.connectSelected()
            }
            MenuItem { text: "&Disconnect"; enabled: connectionController.linkBusy; onTriggered: connection.disconnect() }
            MenuSeparator {}
            MenuItem { text: "E&xit"; onTriggered: window.close() }
        }
        Menu {
            title: "&View"
            Repeater {
                model: [
                    { name: "Device tree", dock: treeDock },
                    { name: "Watchlist", dock: watchDock },
                    { name: "Trend", dock: trendDock },
                    { name: "Details", dock: endpointDock }
                ]
                delegate: MenuItem {
                    required property var modelData
                    text: modelData.name
                    checkable: true
                    checked: modelData.dock.isOpen
                    onTriggered: window.togglePanel(modelData.dock, this)
                }
            }
            Menu {
                title: "&Advanced"
                Repeater {
                    model: [
                        { name: "Batch", dock: batchDock },
                        { name: "Compare endpoint", dock: compareDock },
                        { name: "Your own panel", dock: exampleDock },
                        { name: "Log", dock: logDock }
                    ]
                    delegate: MenuItem {
                        required property var modelData
                        text: modelData.name
                        checkable: true
                        checked: modelData.dock.isOpen
                        onTriggered: window.togglePanel(modelData.dock, this)
                    }
                }
            }
            MenuSeparator {}
            MenuItem { text: "&Find endpoint\tCtrl+K"; onTriggered: window.findEndpoint() }
            MenuItem { text: "&Reset layout"; onTriggered: window.resetLayout() }
        }
        Menu {
            title: "&Device"
            // The connection method's own window (the emulated device's settings),
            // only while connected with that method.
            MenuItem {
                objectName: "methodWindowItem"
                text: connectionController.methodWindowOffered
                      ? "&" + connectionController.activeMethod.deviceWindowTitle + "…" : ""
                visible: connectionController.methodWindowOffered
                height: visible ? implicitHeight : 0
                onTriggered: window.showMethodWindow()
            }
            MenuSeparator { visible: connectionController.methodWindowOffered; height: visible ? implicitHeight : 0 }
            MenuItem {
                text: "&Read all now\tF5"
                enabled: connection.ready && device.watchCount > 0 && !device.watchActive
                onTriggered: device.refreshWatch()
            }
            MenuItem {
                text: (device.watchActive ? "&Stop polling" : "&Start polling") + "\tCtrl+F5"
                enabled: connection.ready && device.watchCount > 0
                onTriggered: window.togglePolling()
            }
            MenuSeparator {}
            MenuItem {
                text: "&Allow changes and calls"
                checkable: true
                checked: device.allowMutations
                enabled: connection.ready && !device.busy
                onTriggered: {
                    device.allowMutations = checked
                    checked = Qt.binding(function() { return device.allowMutations })
                }
            }
        }
        Menu {
            title: "&Help"
            MenuItem { text: "&About Telemetry Client"; onTriggered: about.open() }
        }
    }
    Shortcut { sequence: "F5"; enabled: connection.ready && device.watchCount > 0 && !device.watchActive; onActivated: device.refreshWatch() }
    Shortcut { sequence: "Ctrl+F5"; enabled: connection.ready && device.watchCount > 0; onActivated: window.togglePolling() }
    Shortcut { sequence: "Ctrl+K"; onActivated: window.findEndpoint() }

    footer: StatusBar {
        controller: connectionController
        errorCount: window.errorCount
        onLogRequested: window.showDock(logDock)
    }

    Dialog {
        id: about
        title: "About Telemetry Client"
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Close
        Label {
            width: 420
            wrapMode: Text.Wrap
            text: "A ready program over the Telemetry SDK and Telemetry UX libraries. " +
                  "Docking by KDDockWidgets (KDAB, GPL-2.0/3.0 or commercial)."
        }
    }

    KDDW.DockingArea {
        id: docks
        anchors.fill: parent
        uniqueName: "telemetry-qt-client"
        KDDW.DockWidget {
            id: watchDock
            uniqueName: "telemetry.watch"
            title: "Watchlist"
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(400, 240)
                anchors.fill: parent
                color: "#11151c"
                WatchlistPanel { anchors.fill: parent; provider: device; expanded: true; collapsible: false }
                StartCard {
                    anchors.fill: parent
                    controller: connectionController
                    visible: !connection.ready && device.watchCount === 0
                }
            }
        }
        KDDW.DockWidget {
            id: treeDock
            uniqueName: "telemetry.tree"
            title: "Device tree"
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(230, 220)
                anchors.fill: parent
                color: "#11151c"
                EndpointTreePanel { id: treePanel; anchors.fill: parent; provider: device }
            }
        }
        KDDW.DockWidget {
            id: trendDock
            uniqueName: "telemetry.trend"
            title: "Trend"
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(320, 220)
                anchors.fill: parent
                color: "#11151c"
                Loader { anchors.fill: parent; source: "qrc:/TrendContent.qml" }
            }
        }
        KDDW.DockWidget {
            id: endpointDock
            uniqueName: "telemetry.endpoint"
            title: "Details"
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(300, 200)
                anchors.fill: parent
                color: "#11151c"
                EndpointPanel { anchors.fill: parent; provider: device }
            }
        }
        KDDW.DockWidget {
            id: batchDock
            uniqueName: "telemetry.batch"
            title: "Batch"
            Rectangle {
                anchors.fill: parent
                color: "#11151c"
                BatchPanel { anchors.fill: parent; provider: device }
            }
        }
        KDDW.DockWidget {
            id: compareDock
            uniqueName: "telemetry.compare"
            title: "Compare endpoint"
            Rectangle {
                property var kddockwidgets_min_size: Qt.size(560, 300)
                anchors.fill: parent
                color: "#11151c"
                SplitView {
                    anchors.fill: parent
                    orientation: width < 600 ? Qt.Vertical : Qt.Horizontal
                    EndpointTreePanel {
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
                        SplitView.minimumHeight: 200
                        provider: compareDevice
                    }
                }
            }
        }
        KDDW.DockWidget {
            id: exampleDock
            uniqueName: "example.own"
            title: "Your own panel"
            Rectangle {
                anchors.fill: parent
                color: "#17202b"
                Label {
                    anchors.centerIn: parent
                    width: parent.width - 32
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: "Put your own QML here: it gets the same `device` provider and connection."
                    color: "#b0bfd0"
                }
            }
        }
        KDDW.DockWidget {
            id: logDock
            uniqueName: "telemetry.log"
            title: "Log"
            LogPanel {
                anchors.fill: parent
                model: eventLog
                onCleared: {
                    eventLog.clear()
                    window.errorCount = 0
                }
            }
        }
        // Measurement first: the Watchlist takes the centre and the full height,
        // the tree is on the left, Trend and the Details of the selection share
        // the right column; developer tools open from View > Advanced.
        Component.onCompleted: {
            docks.addDockWidget(watchDock, KDDW.KDDockWidgets.Location_OnLeft)
            docks.addDockWidget(treeDock, KDDW.KDDockWidgets.Location_OnLeft, watchDock, Qt.size(260, 700))
            docks.addDockWidget(trendDock, KDDW.KDDockWidgets.Location_OnRight, watchDock, Qt.size(520, 420))
            docks.addDockWidget(endpointDock, KDDW.KDDockWidgets.Location_OnBottom, trendDock, Qt.size(520, 300))
            endpointDock.addDockWidgetAsTab(batchDock)
            endpointDock.addDockWidgetAsTab(compareDock)
            endpointDock.addDockWidgetAsTab(exampleDock)
            endpointDock.addDockWidgetAsTab(logDock)
            endpointDock.setAsCurrentTab()
            batchDock.close()
            compareDock.close()
            exampleDock.close()
            logDock.close()
            Qt.callLater(function() {
                layout.saveToFile(defaultFile)
                if (savedLayoutExists) {
                    restartLayoutRestored = layout.restoreFromFile(savedFile)
                    if (!restartLayoutRestored)
                        layout.restoreFromFile(defaultFile)
                }
                layoutReady = true
            })
        }
    }
    KDDW.LayoutSaver { id: layout }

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
        if (device.watchActive) device.stopWatch()
        else device.startWatch()
    }
    function togglePanel(dock, item) {
        if (dock.isOpen) dock.close()
        else showDock(dock)
        item.checked = Qt.binding(function() { return dock.isOpen })
    }

    // The Log: connection events and operation results, newest first, bounded.
    property int errorCount: 0
    property var lastOutcomes: ({})
    ListModel { id: eventLog }
    function logEvent(text, problem) {
        eventLog.insert(0, { time: Qt.formatTime(new Date(), "hh:mm:ss"), text: text, problem: problem })
        while (eventLog.count > 500)
            eventLog.remove(eventLog.count - 1)
        if (problem)
            ++errorCount
    }
    Connections {
        target: device
        function onStateChanged() {
            const outcomes = { Write: device.writeOutcome, Command: device.commandOutcome,
                               Service: device.serviceOutcome }
            for (const kind in outcomes) {
                const text = outcomes[kind]
                if (text && text.length > 0 && text !== window.lastOutcomes[kind]) {
                    const problem = /fail|refus|unknown|error|reject|invalid|timeout/i.test(text)
                    window.logEvent(kind + ": " + text, problem)
                }
            }
            window.lastOutcomes = outcomes
        }
    }

    function saveLayoutBeforeClose() {
        // Keep the previous layout if the window closes before it was restored.
        if (!layoutReady)
            return true
        return layout.saveToFile(savedFile)
    }
    function resetLayout() {
        if (!layoutReady)
            return false
        // The default layout places docks; it does not change the window size.
        const w = window.width, h = window.height
        const ok = layout.restoreFromFile(defaultFile)
        window.width = w
        window.height = h
        return ok
    }
    function showDock(dock) {
        dock.show()
        dock.setAsCurrentTab()
    }
    // Ctrl+K: the Device tree comes forward with its search focused.
    function findEndpoint() {
        showDock(treeDock)
        treePanel.find()
    }

    // For telemetry-qt-client-checks: the connection's state as the window shows it.
    property alias selectedId: connectionController.selectedId
    property alias selectionProblem: connectionController.selectionProblem
    property alias selectionText: connectionController.selectionText
    property alias activeText: connectionController.activeText
    property alias methodWindowOffered: connectionController.methodWindowOffered
    function select(id, settings) { return connectionController.select(id, settings) }
    function newestLogEntry() {
        return eventLog.count > 0 ? eventLog.get(0).text : ""
    }
    // Open a panel by its role.
    function showPanelByName(name) {
        const docksByName = { batch: batchDock, compare: compareDock, own: exampleDock, log: logDock,
                              tree: treeDock, watch: watchDock, trend: trendDock, details: endpointDock }
        if (!docksByName[name])
            return false
        showDock(docksByName[name])
        return docksByName[name].isOpen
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
