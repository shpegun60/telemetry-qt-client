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
    title: connection.ready && activeText.length > 0 ? activeText + " — Telemetry Client" : "Telemetry Client"
    color: "#11151c"
    property bool restartLayoutRestored: false
    property bool layoutReady: false
    readonly property bool linkBusy: connection.ready || connection.connecting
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
            border.color: control.enabled ? (control.primary ? "#6fd4bf" : "#647f9e") : "#2a3646"
            border.width: 1
            // The focus ring sits outside the button, on the header, so it shows
            // on the teal primary fill as well.
            Rectangle {
                anchors.fill: parent
                anchors.margins: -3
                radius: 9
                color: "transparent"
                border.width: 2
                border.color: "#6fd4bf"
                visible: control.visualFocus
            }
        }
    }

    // A row in the connection lists: a quiet background, the selection in the
    // accent colour, a focus frame for the keyboard, and Enter as activation.
    component ListRow: ItemDelegate {
        id: row
        signal activated()
        implicitHeight: 30
        Keys.onReturnPressed: row.activated()
        Keys.onEnterPressed: row.activated()
        background: Rectangle {
            radius: 4
            color: row.highlighted ? "#215a68" : row.down ? "#233349" : row.hovered ? "#1f2b3a" : "transparent"
            border.width: row.visualFocus ? 2 : 0
            border.color: "#6fd4bf"
        }
    }

    // An action drawn as a link that the keyboard reaches too: underlined text,
    // a 24 px target, and the focus frame of the lists.
    component LinkButton: ToolButton {
        id: link
        property color tint: "#ffd2d2"
        implicitHeight: 24
        leftPadding: 4
        rightPadding: 4
        topPadding: 0
        bottomPadding: 0
        focusPolicy: Qt.StrongFocus
        contentItem: Label {
            text: link.text
            font.underline: true
            color: link.tint
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 4
            color: link.down ? "#233349" : link.hovered ? "#1f2b3a" : "transparent"
            border.width: link.visualFocus ? 2 : 0
            border.color: "#6fd4bf"
        }
    }

    header: ToolBar {
        background: Rectangle { color: "#1a2533" }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8
            // Where to connect: the chosen method and its target. Opens the
            // connection panel; readable but closed while connected.
            Button {
                id: selector
                objectName: "connectionSelector"
                Layout.preferredWidth: 300
                implicitHeight: 30
                leftPadding: 10
                rightPadding: 10
                focusPolicy: Qt.StrongFocus
                text: window.linkBusy ? window.activeText : window.recoveryPending ? window.recoveryText
                    : window.selectionText
                onClicked: {
                    if (connectionPanel.opened)
                        connectionPanel.close()
                    else if (!window.linkBusy)
                        window.openConnectionPanel(selector.visualFocus ? "first" : "")
                }
                contentItem: RowLayout {
                    spacing: 6
                    Label {
                        objectName: "selectionText"
                        text: selector.text
                        color: window.linkBusy ? "#9fb0c3" : "#e8edf5"
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                    }
                    Label { text: "▾"; color: window.linkBusy ? "#4a5a6c" : "#9fb0c3" }
                }
                background: Rectangle {
                    radius: 6
                    color: window.linkBusy ? "#151d28" : selector.down ? "#2a3c52" : "#17202b"
                    border.color: selector.visualFocus ? "#6fd4bf" : window.linkBusy ? "#2a3646" : "#647f9e"
                    border.width: 1
                }
                ToolTip.visible: hovered
                ToolTip.text: window.linkBusy ? window.activeText + "\nDisconnect to choose another device."
                            : window.selectionProblem.length > 0 ? window.selectionProblem
                            : "Choose where to connect"

                Popup {
                    id: connectionPanel
                    objectName: "connectionPanel"
                    y: selector.height + 4
                    width: 480
                    padding: 12
                    focus: true
                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                    onOpened: {
                        window.loadMethodForm()
                        window.focusPanel()
                    }
                    background: Rectangle { color: "#17202b"; border.color: "#647f9e"; radius: 8 }
                    contentItem: ColumnLayout {
                        spacing: 4
                        Label {
                            visible: window.recentShown.length > 0
                            text: "RECENT"
                            color: "#8597ab"
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Repeater {
                            id: panelRecent
                            model: window.recentShown
                            delegate: ListRow {
                                id: recentRow
                                required property var modelData
                                required property int index
                                objectName: "panelRecent_" + index
                                text: window.methodById(modelData.method).title + " " + modelData.label
                                enabled: !window.recoveryPending || window.isLastAttempt(modelData.method, modelData.settings)
                                Layout.fillWidth: true
                                contentItem: RowLayout {
                                    spacing: 8
                                    Label {
                                        text: window.methodById(recentRow.modelData.method).title
                                        color: "#8597ab"
                                        elide: Text.ElideRight
                                        Layout.preferredWidth: 96
                                    }
                                    Label {
                                        text: recentRow.modelData.label
                                        color: "#e8edf5"
                                        textFormat: Text.PlainText
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                    Label { text: window.whenText(recentRow.modelData.time); color: "#8597ab" }
                                }
                                onClicked: {
                                    window.select(modelData.method, modelData.settings)
                                    connectionPanel.close()
                                }
                                onDoubleClicked: activated()
                                onActivated: {
                                    window.select(modelData.method, modelData.settings)
                                    connectionPanel.close()
                                    window.connectSelected()
                                }
                            }
                        }
                        Label {
                            text: "NEW CONNECTION"
                            color: "#8597ab"
                            font.pixelSize: 11
                            font.bold: true
                            Layout.topMargin: window.recentShown.length > 0 ? 8 : 0
                        }
                        RowLayout {
                            spacing: 12
                            Layout.fillWidth: true
                            ColumnLayout {
                                spacing: 2
                                Layout.preferredWidth: 150
                                Layout.alignment: Qt.AlignTop
                                Repeater {
                                    model: window.methods
                                    delegate: ListRow {
                                        id: methodRow
                                        required property var modelData
                                        objectName: "panelMethod_" + modelData.id
                                        text: modelData.title
                                        enabled: !window.recoveryPending || modelData.id === window.lastAttempt.method
                                        highlighted: window.selectedId === modelData.id
                                        Layout.fillWidth: true
                                        onClicked: window.select(modelData.id, null)
                                        // Enter on a method: into its form, or connect when it has none.
                                        onActivated: {
                                            window.select(modelData.id, null)
                                            if (methodForm.item && methodForm.item.focusFirst)
                                                methodForm.item.focusFirst()
                                            else if (window.selectionProblem.length === 0) {
                                                connectionPanel.close()
                                                window.connectSelected()
                                            }
                                        }
                                        contentItem: Label {
                                            text: methodRow.modelData.title
                                            color: methodRow.highlighted ? "#ffffff" : "#c3cddd"
                                            font.bold: methodRow.highlighted
                                            verticalAlignment: Text.AlignVCenter
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                            ColumnLayout {
                                spacing: 8
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignTop
                                Label {
                                    visible: methodForm.status !== Loader.Ready
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    color: "#9fb0c3"
                                    text: window.selectedMethod ? window.methodHint(window.selectedMethod) : ""
                                }
                                Loader {
                                    id: methodForm
                                    objectName: "methodForm"
                                    Layout.fillWidth: true
                                }
                                Label {
                                    objectName: "selectionProblem"
                                    visible: window.selectionProblem.length > 0 && methodForm.status === Loader.Ready
                                    text: window.selectionProblem
                                    color: "#e0a84a"
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }
            }
            HeaderButton {
                id: connectButton
                objectName: "connectButton"
                primary: !window.linkBusy
                text: connection.connecting ? "Cancel" : connection.ready ? "Disconnect"
                    : window.recoveryPending ? "Reconnect" : "Connect"
                enabled: window.linkBusy || window.recoveryPending || window.selectionProblem.length === 0
                ToolTip.visible: window.recoveryPending && (hovered || visualFocus)
                ToolTip.text: window.recoveryExplanation
                onClicked: {
                    if (window.recoveryPending)
                        window.retry()
                    else
                        window.connectOrDisconnect()
                }
            }
            Rectangle {
                objectName: "connectionChip"
                implicitWidth: chipRow.implicitWidth + 20
                implicitHeight: 30
                radius: 15
                color: connection.ready ? "#164b40" : window.recoveryPending ? "#3a2a10"
                     : window.failure.length > 0 ? "#4d2228" : "#263244"
                RowLayout {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: 8
                    Label {
                        objectName: "connectionState"
                        text: connection.ready ? "Connected"
                            : connection.connecting ? "Connecting…"
                            : window.recoveryPending ? "! Interrupted: reconnect to finish"
                            : window.failure.length > 0 ? "Not connected: " + window.shortError()
                            : window.selectionProblem.length > 0 && !connectionPanel.opened ? window.selectionProblem
                            : "Not connected"
                        color: connection.ready ? "#83e1ce" : window.recoveryPending ? "#e0a84a"
                             : window.failure.length > 0 ? "#ffb4a8" : "#c3cddd"
                        elide: Text.ElideRight
                        Layout.maximumWidth: 420
                        textFormat: Text.PlainText
                    }
                    LinkButton {
                        objectName: "retryLink"
                        visible: !window.linkBusy && !window.recoveryPending && window.failure.length > 0 &&
                                 window.lastAttempt.method !== undefined
                        text: "Retry"
                        onClicked: window.retry()
                        ToolTip.visible: (hovered || visualFocus) && window.failure.length > 0
                        ToolTip.text: window.failure
                    }
                }
                ToolTip.visible: chipArea.containsMouse && (window.failure.length > 0 || window.recoveryPending)
                ToolTip.text: window.recoveryPending ? window.recoveryExplanation : window.failure
                MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
            }
            Rectangle {
                objectName: "pollingChip"
                visible: device.watchActive
                implicitWidth: pollRow.implicitWidth + 16
                implicitHeight: 30
                radius: 15
                color: "#1d3a52"
                RowLayout {
                    id: pollRow
                    anchors.centerIn: parent
                    spacing: 8
                    Label { text: "Polling " + device.watchCount + " · " + device.watchIntervalMs + " ms"; color: "#a8d4f5" }
                    LinkButton {
                        objectName: "stopPolling"
                        text: "Stop"
                        tint: "#d6ecff"
                        onClicked: device.stopWatch()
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
                text: window.recoveryPending ? "&Reconnect" : "&Connect"
                enabled: !window.linkBusy && (window.recoveryPending || window.selectionProblem.length === 0)
                onTriggered: window.recoveryPending ? window.retry() : window.connectSelected()
            }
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
            // The connection method's own window (the emulated device's settings),
            // only while connected with that method.
            MenuItem {
                objectName: "methodWindowItem"
                text: window.methodWindowOffered ? "&" + window.activeMethod.deviceWindowTitle + "…" : ""
                visible: window.methodWindowOffered
                height: visible ? implicitHeight : 0
                onTriggered: window.showMethodWindow()
            }
            MenuSeparator { visible: window.methodWindowOffered; height: visible ? implicitHeight : 0 }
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
                text: connection.ready ? (window.activeText.length > 0 ? window.activeText : "Connected")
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
            LinkButton {
                objectName: "statusErrors"
                text: "errors " + window.errorCount
                tint: window.errorCount > 0 ? "#ffb4a8" : "#9fb0c3"
                font.pixelSize: 12
                onClicked: window.showDock(logDock)
                ToolTip.visible: hovered || visualFocus
                ToolTip.text: "Open the Log"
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
                // Disconnected with nothing watched: where to connect, built from
                // Recent and the connection methods. A click on a recent entry or
                // on a method without settings connects; nothing connects by itself.
                Rectangle {
                    objectName: "startCard"
                    anchors.fill: parent
                    visible: !connection.ready && device.watchCount === 0
                    color: "#11151c"
                    // A row of the card; the one clicked says "Connecting…" while the
                    // others wait, and stays marked when that attempt failed.
                    component StartRow: ListRow {
                        id: startRow
                        property string key
                        property string caption
                        property string detail
                        readonly property bool started: window.startingKey === key
                        text: caption + ", " + detail
                        Layout.fillWidth: true
                        implicitHeight: 34
                        enabled: !window.linkBusy && !window.recoveryPending
                        highlighted: started && !window.linkBusy && window.failure.length > 0
                        contentItem: RowLayout {
                            spacing: 12
                            Label { text: startRow.caption; color: startRow.enabled || (startRow.started && connection.connecting) ? "#e8edf5" : "#6b7a8c"; textFormat: Text.PlainText; elide: Text.ElideRight; Layout.fillWidth: true }
                            Label {
                                text: startRow.started && connection.connecting ? "Connecting…" : startRow.detail
                                color: startRow.started && connection.connecting ? "#a8d4f5" : "#8597ab"
                                textFormat: Text.PlainText
                            }
                        }
                    }
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 480)
                        spacing: 4
                        Label { text: "Connect to a device"; font.pixelSize: 20; font.bold: true; color: "#e8edf5"; Layout.bottomMargin: 8 }
                        Label {
                            objectName: "startFailure"
                            Layout.fillWidth: true
                            Layout.bottomMargin: 8
                            visible: window.failure.length > 0
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            color: "#ffb4a8"
                            text: "The last attempt failed: " + window.failure
                        }
                        Label {
                            visible: window.recoveryPending
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: "#e0a84a"
                            text: window.recoveryExplanation
                        }
                        ListRow {
                            objectName: "startReconnect"
                            visible: window.recoveryPending
                            // The one way forward: in the accent colour.
                            highlighted: true
                            enabled: !window.linkBusy
                            Layout.fillWidth: true
                            implicitHeight: 34
                            Layout.bottomMargin: 10
                            text: "Reconnect to " + window.recoveryText
                            onClicked: activated()
                            onActivated: window.retry()
                        }
                        Label { visible: window.recentShown.length > 0; text: "RECENT"; color: "#8597ab"; font.pixelSize: 11; font.bold: true }
                        Repeater {
                            model: window.recentShown
                            delegate: StartRow {
                                required property var modelData
                                required property int index
                                objectName: "startRecent_" + index
                                key: "recent:" + index
                                caption: window.methodById(modelData.method).title + " · " + modelData.label
                                detail: window.whenText(modelData.time)
                                onClicked: activated()
                                onActivated: {
                                    window.startingKey = key
                                    if (window.select(modelData.method, modelData.settings))
                                        window.connectSelected()
                                }
                            }
                        }
                        Label {
                            text: "NEW CONNECTION"
                            color: "#8597ab"
                            font.pixelSize: 11
                            font.bold: true
                            Layout.topMargin: window.recentShown.length > 0 ? 10 : 0
                        }
                        Repeater {
                            model: window.methods
                            delegate: StartRow {
                                required property var modelData
                                objectName: "startMethod_" + modelData.id
                                key: "method:" + modelData.id
                                caption: modelData.title
                                detail: modelData.description
                                onClicked: activated()
                                onActivated: {
                                    window.startingKey = key
                                    window.startWith(modelData)
                                }
                            }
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
                            Label { text: parent.time; color: "#8597ab"; font.family: "Consolas" }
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

    // Connection methods (doc/CONNECTION_METHODS.md). The window knows only the
    // base class: a method's title, description, settings form, label, problem,
    // open() and close(). Nothing below names a particular method.
    readonly property var methods: connectionMethods
    property string selectedId: ""
    // Settings per method id, as last edited or chosen from Recent.
    property var drafts: ({})
    readonly property var selectedMethod: methodById(selectedId)
    readonly property var selectedSettings: drafts[selectedId] !== undefined ? drafts[selectedId]
                                          : selectedMethod ? selectedMethod.defaults() : ({})
    readonly property string selectionProblem: !selectedMethod ? "Choose where to connect"
        : recoveryPending && !isLastAttempt(selectedId, selectedSettings)
            ? qsTr("Reconnect to %1 first: a request to it did not finish.").arg(recoveryText)
        : selectedMethod.problem(selectedSettings)
    // A request was interrupted: the session recovers only with the same device.
    readonly property bool recoveryPending: connection.recoveryRequired && !linkBusy
    readonly property string recoveryText: lastAttempt.method !== undefined && methodById(lastAttempt.method)
        ? textFor(methodById(lastAttempt.method), lastAttempt.settings) : "the previous device"
    readonly property string recoveryExplanation: qsTr("A request to %1 did not finish before the connection " +
        "dropped. Reconnect to %1 to find out whether it ran; other devices are unavailable until then. If it " +
        "will not come back, restarting the program gives the request up.").arg(recoveryText)
    // C2: the device that waits is selected again, so the main button reconnects it.
    onRecoveryPendingChanged: if (recoveryPending && lastAttempt.method !== undefined)
        select(lastAttempt.method, lastAttempt.settings)
    readonly property string selectionText: textFor(selectedMethod, selectedSettings)
    // The connection in progress or established, and the method that made it.
    property var activeMethod: null
    property var activeSettings: ({})
    property string activeText: ""
    // Why the last open() was refused before the session started; the
    // session's own error otherwise.
    property string openFailure: ""
    readonly property string failure: openFailure.length > 0 ? openFailure : connection.lastError
    readonly property bool methodWindowOffered: connection.ready && activeMethod !== null &&
                                                activeMethod.deviceWindow.toString().length > 0
    // Recent entries this build can use; the others stay stored, unseen.
    readonly property var recentShown: connectionHistory.recent.filter(function(entry) {
        return methodById(entry.method) !== null
    })
    // The last attempt {method, settings}: what Retry repeats.
    property var lastAttempt: ({})
    // The start-card row that started the attempt, to mark it.
    property string startingKey: ""
    // Where the focus goes when the panel opens: "", "first" (the first Recent
    // entry, else the form) or "form".
    property string panelFocus: ""

    function methodById(id) {
        for (let i = 0; i < methods.length; ++i)
            if (methods[i].id === id)
                return methods[i]
        return null
    }
    function textFor(method, settings) {
        if (!method)
            return "Choose a device"
        const target = method.label(settings)
        return target.length > 0 ? method.title + " · " + target : method.title
    }
    function methodHint(method) {
        return method.deviceWindow.toString().length > 0
            ? method.description + ". While connected, Device \u203a " + method.deviceWindowTitle + "\u2026 opens its settings."
            : method.description + "."
    }
    // Choose a method, with settings (from Recent) or with what it had last.
    function select(id, settings) {
        const method = methodById(id)
        if (!method)
            return false
        if (settings) {
            const next = Object.assign({}, drafts)
            next[id] = Object.assign({}, method.defaults(), settings)
            drafts = next
        }
        selectedId = id
        if (connectionPanel.opened)
            loadMethodForm()
        return true
    }
    function setSettings(settings) {
        const next = Object.assign({}, drafts)
        next[selectedId] = settings
        drafts = next
    }
    function loadMethodForm() {
        const form = selectedMethod ? selectedMethod.settingsForm.toString() : ""
        if (form.length === 0)
            methodForm.source = ""
        else
            methodForm.setSource(form, { settings: selectedSettings })
    }
    function openConnectionPanel(focusTarget) {
        if (linkBusy)
            return false
        panelFocus = focusTarget || ""
        if (connectionPanel.opened)
            focusPanel()
        else
            connectionPanel.open()
        return true
    }
    // Called once the panel is open and its form built.
    function focusPanel() {
        const target = panelFocus
        panelFocus = ""
        if (target === "first" && panelRecent.count > 0)
            panelRecent.itemAt(0).forceActiveFocus(Qt.TabFocusReason)
        else if (target.length > 0 && methodForm.item && methodForm.item.focusFirst)
            methodForm.item.focusFirst()
    }
    // A start-card method row: connect at once when there is nothing to fill
    // in, else open the panel on that method.
    function startWith(method) {
        select(method.id, null)
        if (method.settingsForm.toString().length === 0 && selectionProblem.length === 0)
            return connectSelected()
        return openConnectionPanel("form")
    }
    function connectSelected() {
        if (linkBusy || !selectedMethod || selectionProblem.length > 0)
            return false
        const method = selectedMethod
        const settings = selectedSettings
        lastAttempt = { method: method.id, settings: settings }
        activeMethod = method
        activeSettings = settings
        activeText = textFor(method, settings)
        openFailure = ""
        const reason = method.open(settings)
        if (reason.length > 0) {
            activeMethod = null
            openFailure = reason
            logEvent("Could not connect to " + activeText + ": " + reason, true)
            return false
        }
        return true
    }
    function isLastAttempt(id, settings) {
        const method = methodById(id)
        return method !== null && lastAttempt.method === id &&
               method.label(settings) === method.label(lastAttempt.settings)
    }
    // Retry the attempt that failed, even if the selection changed since.
    function retry() {
        return lastAttempt.method !== undefined && select(lastAttempt.method, lastAttempt.settings) && connectSelected()
    }
    function connectOrDisconnect() {
        if (linkBusy)
            connection.disconnect()
        else
            connectSelected()
    }
    // The connection ended: the method releases what it took (the emulated
    // device closes), and its window closes with it.
    function releaseMethod() {
        if (methodWindow.item)
            methodWindow.item.close()
        if (activeMethod)
            activeMethod.close()
        activeMethod = null
    }
    function rememberActive() {
        if (activeMethod) {
            const label = activeMethod.label(activeSettings)
            connectionHistory.remember(activeMethod.id, activeSettings, label, label.length > 0)
        }
    }
    // The time today, "yesterday", else the date: short forms of the user's locale.
    function whenText(iso) {
        const time = new Date(iso)
        if (!iso || isNaN(time.getTime()))
            return ""
        const now = new Date()
        if (time.toDateString() === now.toDateString())
            return time.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
        const yesterday = new Date(now.getFullYear(), now.getMonth(), now.getDate() - 1)
        return time.toDateString() === yesterday.toDateString() ? qsTr("yesterday")
             : time.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }
    Connections {
        target: methodForm.item
        ignoreUnknownSignals: true
        function onEdited(settings) { window.setSettings(settings) }
        function onSubmitted() {
            if (window.selectionProblem.length > 0)
                return
            connectionPanel.close()
            window.connectSelected()
        }
    }
    // The method's own window, made when first opened.
    Loader { id: methodWindow }
    function showMethodWindow() {
        if (!methodWindowOffered)
            return false
        if (!methodWindow.item || methodWindow.item.method !== activeMethod)
            methodWindow.setSource(activeMethod.deviceWindow, { method: activeMethod })
        if (!methodWindow.item)
            return false
        methodWindow.item.show()
        methodWindow.item.raise()
        methodWindow.item.requestActivate()
        return true
    }
    // At start: a connection given on the command line, else the last
    // successful one, else the first method. Selecting never connects.
    Component.onCompleted: {
        const start = startSelection.method ? startSelection : connectionHistory.last
        if (!(start && start.method && select(start.method, start.settings)) && methods.length > 0)
            select(methods[0].id, null)
        if (connectAtStart)
            Qt.callLater(connectSelected)
    }
    function shortError() {
        const text = failure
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
            if (wasBusy && (state === "idle" || state === "failed"))
                window.releaseMethod()
            const target = window.activeText.length > 0 ? window.activeText : "the device"
            if (state === "ready") {
                window.openFailure = ""
                window.rememberActive()
                window.logEvent("Connected to " + target, false)
            }
            else if (state === "connecting") window.logEvent("Connecting to " + target, false)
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
