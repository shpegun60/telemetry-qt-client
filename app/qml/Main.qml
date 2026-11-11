// Telemetry Client window: the reusable Telemetry UX panels in movable docks.
// Design: doc/WINDOW_DESIGN.md. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import com.kdab.dockwidgets 2.0 as KDDW

ApplicationWindow {
    id: window
    width: 1360
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    title: "Telemetry Client"
    color: "#11151c"
    property bool restartLayoutRestored: false
    property bool layoutReady: false
    // The address of the connection in progress or established ("host:port").
    property string activeAddress: ""
    readonly property bool linkBusy: connection.ready || connection.connecting
    palette.window: "#11151c"
    palette.windowText: "#e8edf5"
    palette.base: "#17202b"
    palette.text: "#e8edf5"
    palette.button: "#233349"
    palette.buttonText: "#e8edf5"
    palette.highlight: "#215a68"
    palette.highlightedText: "#ffffff"
    palette.placeholderText: "#718297"

    // A framed button that reads as a button on the dark header, with a clearly
    // dimmed disabled state; `primary` marks the one main action.
    component HeaderButton: Button {
        id: control
        property bool primary: false
        implicitHeight: 30
        leftPadding: 14
        rightPadding: 14
        contentItem: Label {
            text: control.text
            font.bold: control.primary
            color: control.enabled ? (control.primary ? "#06231d" : "#e8edf5") : "#6b7a8c"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: !control.enabled ? "#1b2533"
                 : control.primary ? (control.down ? "#4fb8a3" : "#6fd4bf")
                 : (control.down ? "#33475f" : "#2a3c52")
            border.color: control.enabled ? (control.primary ? "#6fd4bf" : "#4a6380") : "#2a3646"
            border.width: 1
        }
    }

    header: ToolBar {
        background: Rectangle { color: "#1a2533" }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8
            ComboBox {
                id: address
                objectName: "addressInput"
                editable: true
                model: window.deviceChoices
                Layout.preferredWidth: 230
                enabled: !window.linkBusy
                Component.onCompleted: editText = startupHost + ":" + startupPort
                onAccepted: if (connectButton.enabled) window.connectOrDisconnect()
                ToolTip.visible: hovered && !window.linkBusy
                ToolTip.text: "A device address as host:port, or the emulated device"
            }
            HeaderButton {
                id: connectButton
                objectName: "connectButton"
                primary: !window.linkBusy
                text: window.linkBusy ? "Disconnect" : "Connect"
                enabled: window.linkBusy || window.parseAddress(address.editText).valid
                onClicked: window.connectOrDisconnect()
            }
            Rectangle {
                objectName: "connectionChip"
                implicitWidth: chipRow.implicitWidth + 20
                implicitHeight: 28
                radius: 14
                color: connection.ready ? "#164b40" : connection.lastError.length > 0 ? "#4d2228" : "#263244"
                RowLayout {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: 8
                    Label {
                        objectName: "connectionState"
                        text: connection.ready ? "Connected · " + window.activeAddress
                            : connection.connecting ? "Connecting to " + window.activeAddress + "…"
                            : connection.lastError.length > 0 ? "Not connected: " + window.shortError()
                            : "Not connected"
                        color: connection.ready ? "#83e1ce" : connection.lastError.length > 0 ? "#ff9b9b" : "#c3cddd"
                        textFormat: Text.PlainText
                    }
                    Label {
                        visible: !window.linkBusy && connection.lastError.length > 0 && window.activeAddress.length > 0
                        text: "<u>Retry</u>"
                        textFormat: Text.StyledText
                        color: "#ffd2d2"
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: window.connectTo(window.activeAddress) }
                    }
                }
                ToolTip.visible: chipArea.containsMouse && connection.lastError.length > 0
                ToolTip.text: connection.lastError
                MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
            }
            Rectangle {
                objectName: "pollingChip"
                visible: device.watchActive
                implicitWidth: pollRow.implicitWidth + 16
                implicitHeight: 28
                radius: 14
                color: "#1d3a52"
                RowLayout {
                    id: pollRow
                    anchors.centerIn: parent
                    spacing: 8
                    Label { text: "Polling " + device.watchCount + " · " + device.watchIntervalMs + " ms"; color: "#a8d4f5" }
                    Label {
                        text: "<u>Stop</u>"
                        textFormat: Text.StyledText
                        color: "#d6ecff"
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: device.stopWatch() }
                    }
                }
            }
            Item { Layout.fillWidth: true }
            HeaderButton {
                objectName: "allowChanges"
                text: device.allowMutations ? "Changes allowed · Lock" : "Read-only"
                enabled: connection.ready && !device.busy
                onClicked: device.allowMutations = !device.allowMutations
                background: Rectangle {
                    radius: 6
                    color: !parent.enabled ? "#1b2533" : device.allowMutations ? "#5a3d12" : "#2a3c52"
                    border.color: device.allowMutations ? "#e0a84a" : "#4a6380"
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
            MenuItem { text: "&Connect"; enabled: !window.linkBusy && window.parseAddress(address.editText).valid; onTriggered: window.connectOrDisconnect() }
            MenuItem { text: "&Disconnect"; enabled: window.linkBusy; onTriggered: connection.disconnect() }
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
            MenuItem {
                objectName: "emulatedSettingsItem"
                text: "&Emulated device settings…"
                visible: window.emulatedAvailable
                height: visible ? implicitHeight : 0
                enabled: window.usingEmulated && connection.ready
                onTriggered: window.showEmulatedSettings()
            }
            MenuSeparator { visible: window.emulatedAvailable; height: visible ? implicitHeight : 0 }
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

    footer: Rectangle {
        implicitHeight: 26
        color: "#151d28"
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 16
            Label {
                objectName: "statusLink"
                text: connection.ready ? "TCP " + window.activeAddress + " · " + (connection.readManySupported ? "ReadMany" : "single reads")
                    : connection.connecting ? "Connecting…" : "Not connected"
                color: "#9fb0c3"
                font.pixelSize: 12
            }
            Label {
                objectName: "statusWatch"
                text: device.watchCount > 0 ? device.watchCount + " watched · " + device.watchStatus : ""
                color: "#9fb0c3"
                font.pixelSize: 12
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Label {
                objectName: "statusErrors"
                text: "errors " + window.errorCount
                color: window.errorCount > 0 ? "#ffb4a8" : "#9fb0c3"
                font.pixelSize: 12
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: window.showDock(logDock) }
                ToolTip.visible: errorsArea.containsMouse
                ToolTip.text: "Open the Log"
                MouseArea { id: errorsArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
            }
            Label {
                visible: connection.ready
                text: device.statusText
                color: "#9fb0c3"
                font.pixelSize: 12
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.maximumWidth: 420
            }
        }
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
                // First run and every disconnected moment: where to connect, in place
                // of an empty list. Nothing here connects or reads by itself.
                Rectangle {
                    objectName: "startCard"
                    anchors.fill: parent
                    visible: !window.linkBusy
                    color: "#11151c"
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 480)
                        spacing: 12
                        Label { text: "Connect to a device"; font.pixelSize: 20; font.bold: true; color: "#e8edf5" }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: "#9fb0c3"
                            text: "Pick a device, or type an address (host:port) in the header and press Connect."
                        }
                        Repeater {
                            model: window.deviceChoices
                            delegate: HeaderButton {
                                required property string modelData
                                text: modelData
                                Layout.fillWidth: true
                                onClicked: { address.editText = modelData; window.connectTo(modelData) }
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: connection.lastError.length > 0
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            color: "#ffb4a8"
                            text: "The last attempt failed: " + connection.lastError +
                                  "\nCheck the address, and that the device is switched on and reachable."
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: window.emulatedAvailable && demoDevice.error.length > 0
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            color: "#ffb4a8"
                            text: window.emulatedAvailable ? "The emulated device could not start: " + demoDevice.error : ""
                        }
                    }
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
            Rectangle {
                anchors.fill: parent
                color: "#11151c"
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    RowLayout {
                        Label { text: eventLog.count + " events, newest first"; color: "#9fb0c3"; Layout.fillWidth: true }
                        HeaderButton { text: "Clear"; enabled: eventLog.count > 0; onClicked: { eventLog.clear(); window.errorCount = 0 } }
                    }
                    ListView {
                        objectName: "logView"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: eventLog
                        ScrollBar.vertical: ScrollBar {}
                        delegate: RowLayout {
                            required property string time
                            required property string text
                            required property bool problem
                            width: ListView.view.width
                            spacing: 10
                            Label { text: parent.time; color: "#718297"; font.family: "Consolas" }
                            Label {
                                text: parent.text
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: parent.problem ? "#ffb4a8" : "#e8edf5"
                                Layout.fillWidth: true
                            }
                        }
                    }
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

    // The emulated device's settings window, made only when the device is built in.
    Loader {
        id: emulatedSettings
        active: window.emulatedAvailable
        sourceComponent: EmulatedDeviceWindow { device: demoDevice }
    }
    function showEmulatedSettings() {
        if (!emulatedSettings.item)
            return false
        emulatedSettings.item.show()
        emulatedSettings.item.raise()
        emulatedSettings.item.requestActivate()
        return true
    }

    // The emulated device is one of the devices in the list: Connect starts it
    // inside the program and connects; Disconnect closes it. The user never
    // manages it, and nothing else in the window mentions it.
    readonly property string emulatedLabel: "Emulated device"
    readonly property bool emulatedAvailable: demoDevice !== null
    // For telemetry-qt-client-checks: the emulated device behind the list entry.
    readonly property var demoDeviceObject: demoDevice
    readonly property var deviceChoices: (emulatedAvailable ? [emulatedLabel] : []).concat(connectionHistory.recent)
    property bool usingEmulated: false

    // "host:port" (a bare host takes port 5577), or the emulated device.
    function parseAddress(text) {
        const value = (text || "").trim()
        if (value.length === 0)
            return { valid: false }
        if (value === emulatedLabel)
            return { valid: emulatedAvailable, emulated: true, text: emulatedLabel }
        const colon = value.lastIndexOf(":")
        const host = colon < 0 ? value : value.substring(0, colon).trim()
        const port = colon < 0 ? 5577 : Number(value.substring(colon + 1))
        const valid = host.length > 0 && Number.isInteger(port) && port >= 1 && port <= 65535
        return { valid: valid, host: host, port: port, text: host + ":" + port }
    }
    function connectTo(text) {
        const target = parseAddress(text)
        if (!target.valid || linkBusy)
            return false
        activeAddress = target.text
        usingEmulated = target.emulated === true
        if (!usingEmulated)
            return connection.connectTcpReference(target.host, target.port)
        // Started here; onReady below connects once it listens.
        return demoDevice.running ? connectEmulated(demoDevice.address) : demoDevice.start()
    }
    function connectEmulated(deviceAddress) {
        const target = parseAddress(deviceAddress)
        return target.valid && !linkBusy && connection.connectTcpReference(target.host, target.port)
    }
    function connectOrDisconnect() {
        if (linkBusy)
            connection.disconnect()
        else
            connectTo(address.editText)
    }
    function shortError() {
        const text = connection.lastError
        return text.length > 60 ? text.substring(0, 57) + "…" : text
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
    // The emulated device reports its address once it listens: connect to it.
    Connections {
        target: demoDevice
        ignoreUnknownSignals: true
        function onReady(deviceAddress) {
            if (window.usingEmulated)
                window.connectEmulated(deviceAddress)
        }
    }
    // The Log: connection events and operation results, newest first, bounded.
    property int errorCount: 0
    property string lastLinkState: "idle"
    property var lastOutcomes: ({})
    ListModel { id: eventLog }
    // For telemetry-qt-client-checks: the newest Log entry.
    function newestLogEntry() {
        return eventLog.count > 0 ? eventLog.get(0).text : ""
    }
    function logEvent(text, problem) {
        eventLog.insert(0, { time: Qt.formatTime(new Date(), "hh:mm:ss"), text: text, problem: problem })
        while (eventLog.count > 500)
            eventLog.remove(eventLog.count - 1)
        if (problem)
            ++errorCount
    }
    Connections {
        target: connection
        function onStateChanged() {
            const state = connection.ready ? "ready" : connection.connecting ? "connecting"
                        : connection.lastError.length > 0 ? "failed" : "idle"
            if (state === window.lastLinkState)
                return
            const wasBusy = window.lastLinkState === "ready" || window.lastLinkState === "connecting"
            window.lastLinkState = state
            if (wasBusy && (state === "idle" || state === "failed") && window.usingEmulated && demoDevice) {
                demoDevice.stop()
                window.usingEmulated = false
                if (emulatedSettings.item)
                    emulatedSettings.item.close()
            }
            if (state === "ready") window.logEvent("Connected to " + window.activeAddress, false)
            else if (state === "connecting") window.logEvent("Connecting to " + window.activeAddress, false)
            else if (state === "failed") window.logEvent("Connection failed: " + connection.lastError, true)
            else window.logEvent("Disconnected", false)
        }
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
    // Remember an address only once a connection to it succeeded.
    Connections {
        target: connection
        function onStateChanged() {
            // The emulated device is always first in the list: not remembered.
            if (connection.ready && window.activeAddress.length > 0 && !window.usingEmulated)
                connectionHistory.remember(window.activeAddress)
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
    // For telemetry-qt-client-checks: open a panel by its role.
    function showPanelByName(name) {
        const docksByName = { batch: batchDock, compare: compareDock, own: exampleDock, log: logDock,
                              tree: treeDock, watch: watchDock, trend: trendDock, details: endpointDock }
        if (!docksByName[name])
            return false
        showDock(docksByName[name])
        return docksByName[name].isOpen
    }
    // Layout checks (telemetry-qt-client-checks): a state that differs from the
    // default in every saved aspect, so restoring nothing cannot pass.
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
