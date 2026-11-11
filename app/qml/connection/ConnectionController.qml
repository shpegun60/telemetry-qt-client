// The connection's state and actions, apart from how they are shown: the chosen
// method and its settings, the attempt in progress, Recent, and the recovery of
// an interrupted request. It knows only the base class of the methods (title,
// description, settings form, label, problem, open, close); nothing here names
// a particular one. Design: doc/CONNECTION_METHODS.md. MIT.
import QtQuick

QtObject {
    id: controller

    readonly property var methods: connectionMethods
    readonly property bool linkBusy: connection.ready || connection.connecting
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
    readonly property string selectionText: textFor(selectedMethod, selectedSettings)
    // A request was interrupted: the session recovers only with the same device.
    readonly property bool recoveryPending: connection.recoveryRequired && !linkBusy
    readonly property string recoveryText: lastAttempt.method !== undefined && methodById(lastAttempt.method)
        ? textFor(methodById(lastAttempt.method), lastAttempt.settings) : "the previous device"
    readonly property string recoveryExplanation: qsTr("A request to %1 did not finish before the connection " +
        "dropped. Reconnect to %1 to find out whether it ran; other devices are unavailable until then. If it " +
        "will not come back, restarting the program gives the request up.").arg(recoveryText)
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

    // A line for the Log.
    signal logged(string text, bool problem)
    // The selection changed: a shown settings form loads again.
    signal selected()
    // The connection panel should open, its focus on "first" (the first Recent
    // entry, else the form) or "form".
    signal panelRequested(string focusTarget)
    // The connection ended and the method released what it took.
    signal released()

    // The device that waits is selected again, so the main button reconnects it.
    onRecoveryPendingChanged: if (recoveryPending && lastAttempt.method !== undefined)
        select(lastAttempt.method, lastAttempt.settings)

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
            ? method.description + ". While connected, Device › " + method.deviceWindowTitle + "… opens its settings."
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
        selected()
        return true
    }
    function setSettings(settings) {
        const next = Object.assign({}, drafts)
        next[selectedId] = settings
        drafts = next
    }
    // A start-card method row: connect at once when there is nothing to fill
    // in, else open the panel on that method.
    function startWith(method) {
        select(method.id, null)
        if (method.settingsForm.toString().length === 0 && selectionProblem.length === 0)
            return connectSelected()
        if (linkBusy)
            return false
        panelRequested("form")
        return true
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
            logged("Could not connect to " + activeText + ": " + reason, true)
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
    function release() {
        released()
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
    function shortError() {
        const text = failure
        return text.length > 60 ? text.substring(0, 57) + "…" : text
    }

    // The session's state: release the method when a connection ends, remember
    // a successful one, and log every change.
    property string lastLinkState: "idle"
    readonly property Connections stateWatch: Connections {
        target: connection
        function onStateChanged() {
            const state = connection.ready ? "ready" : connection.connecting ? "connecting"
                        : connection.lastError.length > 0 ? "failed" : "idle"
            if (state === controller.lastLinkState)
                return
            const wasBusy = controller.lastLinkState === "ready" || controller.lastLinkState === "connecting"
            controller.lastLinkState = state
            if (wasBusy && (state === "idle" || state === "failed"))
                controller.release()
            const target = controller.activeText.length > 0 ? controller.activeText : "the device"
            if (state === "ready") {
                controller.openFailure = ""
                controller.rememberActive()
                controller.logged("Connected to " + target, false)
            }
            else if (state === "connecting") controller.logged("Connecting to " + target, false)
            else if (state === "failed") controller.logged("Connection failed: " + connection.lastError, true)
            else controller.logged("Disconnected", false)
        }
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
}
