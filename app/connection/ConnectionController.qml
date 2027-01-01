// The connection's state and actions, apart from how they are shown: the chosen
// method and its settings, the attempt in progress, Recent, and the recovery of
// a connection that broke in the middle of a request. It knows only the base class of the methods (title,
// description, settings form, label, problem, open, close); nothing here names
// a particular one. Design: doc/CONNECTION_METHODS.md. MIT.
import QtQuick
import Telemetry.Client 1.0 as Client
import "Format.js" as Format

QtObject {
    id: controller
    objectName: "connectionController"

    // The session that connects, Recent, and the methods of this build.
    required property QtObject session
    // What the connected device is called, "" where it has no name.
    property string shownName: ""
    // The names that are given on this computer (DeviceNaming).
    property QtObject naming: null
    onShownNameChanged: nameActive()
    // The operator's Disconnect: a close that lets the requests on the wire finish first.
    required property QtObject closer
    required property QtObject history
    required property var methods
    // ConnectionLook: when a device that went is asked for again. It is looked for while somebody wants it back: a
    // connection broke off in the middle of a recording, which waits for its device (WatchRecording.deviceWanted).
    required property QtObject searcher
    property bool deviceWanted: false
    readonly property bool looking: searcher.looking
    // "Pump 3 on COM6", for as long as it is.
    readonly property string lookingFor: looking ? held.text : ""
    // The attempt in progress is one that nobody pressed for.
    property bool byItself: false
    // The connection there was last: how it was made, and what the device is called and where.
    property var held: ({ text: "" })
    // What to select at start ({method, settings}, or empty for the last
    // connection), and whether to connect to it at once.
    property var initialSelection: ({})
    property bool connectInitially: false
    readonly property bool linkEstablished: session.ready || session.filesOnly
    // A try that nobody pressed for keeps nobody from connecting: it gives way (begin()).
    readonly property bool linkBusy: linkEstablished || (session.connecting && !byItself)
    // Over a slow link the device's description takes seconds to come, so once
    // an attempt has taken one, how much of it is in is said.
    property bool connectingSlowly: false
    readonly property Timer connectingTimer: Timer {
        interval: 1000
        running: controller.session.connecting
        onTriggered: controller.connectingSlowly = true
        onRunningChanged: if (running) controller.connectingSlowly = false
    }
    readonly property bool progressKnown: session.connecting && connectingSlowly && session.descriptorTotal > 0
    readonly property string connectingText: progressKnown
        ? qsTr("Connecting… %1 %").arg(Math.floor(100 * session.descriptorReceived / session.descriptorTotal))
        : qsTr("Connecting…")
    readonly property string progressText: progressKnown
        ? qsTr("Reading the device's description: %1 of %2 KiB")
              .arg(Math.ceil(session.descriptorReceived / 1024)).arg(Math.ceil(session.descriptorTotal / 1024))
        : ""
    // The close is waiting for the device to answer what is on the wire.
    readonly property bool closing: closer.closing
    readonly property string limitationLabel: {
        switch (session.limitation) {
        case Client.ConnectionSession.NoDescriptor: return qsTr("no descriptor")
        case Client.ConnectionSession.DescriptorUnreadable: return qsTr("descriptor unreadable")
        case Client.ConnectionSession.DescriptorSize: return qsTr("invalid descriptor size")
        case Client.ConnectionSession.DescriptorRejected: return qsTr("descriptor rejected")
        case Client.ConnectionSession.Capability: return qsTr("capability mismatch")
        default: return qsTr("telemetry unavailable")
        }
    }
    property string selectedId: ""
    // Settings per method id, as last edited or chosen from Recent.
    property var drafts: ({})
    readonly property var selectedMethod: methodById(selectedId)
    readonly property var selectedSettings: drafts[selectedId] !== undefined ? drafts[selectedId]
                                          : selectedMethod ? selectedMethod.defaults() : ({})
    readonly property string selectionProblem: !selectedMethod ? qsTr("Choose where to connect") : selectedMethod.problem(selectedSettings)
    readonly property string selectionText: textFor(selectedMethod, selectedSettings)
    // The connection ended in the middle of a request, as a pulled cable mostly ends it. The device that went
    // is offered first; what was sent to it and not answered stands in Problems.
    readonly property bool recoveryPending: session.recoveryRequired && !linkBusy
    // It is still the one chosen: Connect means that device.
    readonly property bool reconnects: recoveryPending && isLastAttempt(selectedId, selectedSettings)
    readonly property string recoveryText: lastAttempt.method !== undefined && methodById(lastAttempt.method)
        ? textFor(methodById(lastAttempt.method), lastAttempt.settings) : qsTr("the previous device")
    readonly property string recoveryExplanation: qsTr("The connection to %1 ended in the middle of a request. Reconnect to it, or choose another device.").arg(recoveryText)
    // The connection in progress or established, and the method that made it.
    property var activeMethod: null
    property var activeSettings: ({})
    property string activeText: ""
    // Where the connected device's files go when it has no identity file.
    property string activeFolderName: ""
    // Why the last open() was refused before the session started; the
    // session's own error otherwise.
    property string openFailure: ""
    readonly property string failure: openFailure.length > 0 ? openFailure : session.lastError
    readonly property bool methodWindowOffered: linkEstablished && activeMethod !== null &&
                                                activeMethod.deviceWindow.toString().length > 0
    // Recent entries this build can use; the others stay stored, unseen.
    // Each with what its device is called now, `called`: "" where it has said neither a name nor an ID.
    readonly property var recentShown: {
        const shown = history.recent.filter(function(entry) { return methodById(entry.method) !== null })
        void (naming ? naming.turn : 0)
        const called = naming ? naming.calledAll(shown) : shown.map(entry => entry.name || "")
        return shown.map((entry, at) => Object.assign({}, entry, { called: called[at] }))
    }
    // The last attempt {method, settings}: what Retry repeats.
    property var lastAttempt: ({})
    // The active method asked to be connected again (reopenRequested): from
    // the disconnect until it opens again. Its window stays open meanwhile.
    property bool reopening: false

    // A line for the Log.
    signal logged(string text, bool problem)
    // The selection changed: a shown settings form loads again.
    signal selected()
    // The connection panel should open, its focus on "first" (the first Recent
    // entry, else the form) or "form".
    signal panelRequested(string focusTarget)
    // The connection ended and the method released what it took.
    signal released()
    // A connection succeeded: what made it, for the open project to keep.
    signal remembered(string method, var settings, string label)

    // The device that went is selected again, so the main button reconnects it.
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
            return qsTr("Choose a device")
        const target = method.label(settings)
        return target.length > 0 ? qsTr("%1 · %2").arg(method.title).arg(target) : method.title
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
    // A person connects, to the device that went or to another.
    function connectSelected() { return begin(false) }
    // alone: nobody pressed for it, and it is for the same device alone (ConnectionSession::giveUpRecovery()).
    function begin(alone) {
        if (linkBusy || !selectedMethod || selectionProblem.length > 0)
            return false
        if (session.connecting)
            closer.close()
        // Another one was chosen: the one that went is not looked for beside it.
        if (looking && !(held.method === selectedId && sameSettings(selectedMethod, selectedSettings, held.settings)))
            giveUp()
        return connectWith(selectedMethod, selectedSettings, alone)
    }
    function connectWith(method, settings, alone) {
        lastAttempt = { method: method.id, settings: settings }
        activeMethod = method
        activeSettings = settings
        activeText = textFor(method, settings)
        activeFolderName = method.folderName(settings)
        openFailure = ""
        byItself = alone
        if (!alone)
            session.giveUpRecovery()
        const reason = method.open(settings)
        if (reason.length > 0) {
            activeMethod = null
            openFailure = reason
            if (!looking)
                logged(qsTr("Could not connect to %2: %1").arg(reason).arg(activeText), true)
            return false
        }
        return true
    }
    // Somebody said not to look for it: until it is there, or another break.
    property bool givenUp: false
    onDeviceWantedChanged: {
        if (deviceWanted) {
            lookAgain()
        } else {
            if (looking)
                stopLooking()
            givenUp = false
        }
    }
    // Asked for whenever the connection is gone, too: one that breaks off before the recording has gone on wants it still.
    // While there is a device, and while it is looked for already, this does nothing.
    function lookAgain() {
        if (deviceWanted && !givenUp && held.method !== undefined)
            searcher.start()
    }
    function giveUp() {
        givenUp = true
        searcher.stop()
    }
    readonly property Connections searching: Connections {
        target: controller.searcher
        // As it was made before, whatever has been typed or chosen in the panel since.
        function onDue() {
            const method = controller.methodById(controller.held.method)
            if (method !== null && !controller.linkBusy && !controller.session.connecting)
                controller.connectWith(method, controller.held.settings, true)
        }
    }
    function stopLooking() {
        if (!looking)
            return
        const target = held.text
        giveUp()
        if (session.connecting)
            closer.close()
        logged(qsTr("Stopped looking for %1").arg(target), false)
    }
    function isLastAttempt(id, settings) {
        const method = methodById(id)
        return method !== null && lastAttempt.method === id && sameSettings(method, settings, lastAttempt.settings)
    }
    function sameSettings(method, one, other) { return method.label(one) === method.label(other) }
    // Retry the attempt that failed, even if the selection changed since.
    function retry() { return again(false) }
    function again(byItself) {
        return lastAttempt.method !== undefined && select(lastAttempt.method, lastAttempt.settings) && begin(byItself)
    }
    // What the active method serves changed: disconnect, then connect again
    // with the same method and settings once it has closed.
    function reopen(method) {
        if (method !== activeMethod || !linkEstablished || reopening)
            return false
        reopening = true
        logged(qsTr("Reconnecting to %1: it serves a new model").arg(activeText), false)
        closeConnection()
        return true
    }
    // A deliberate end of the connection, by the operator or by the method asking to open again.
    function closeConnection() {
        if (!reopening)
            givenUp = true
        closer.close()
    }
    // The person's Disconnect, which is Cancel while it connects and Stop looking while a device is looked for.
    function endConnection() {
        if (looking)
            stopLooking()
        else
            closeConnection()
    }
    function connectOrDisconnect() {
        if (linkBusy || looking)
            endConnection()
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
            history.remember(activeMethod.id, activeSettings, label, label.length > 0)
            remembered(activeMethod.id, activeSettings, label)
        }
    }
    // It says its name a moment after it is connected, and may be given another.
    function nameActive() {
        if (!activeMethod || !linkEstablished)
            return
        const place = activeMethod.label(activeSettings)
        history.setDevice(activeMethod.id, place, session.deviceId, session.deviceName, session.keepsName)
        hold(naming ? naming.told(session.deviceId, session.deviceName, session.keepsName) : shownName)
    }
    function hold(name) {
        // "serial:COM6" is COM6 to a person.
        const target = session.target()
        const place = target.slice(target.indexOf(":") + 1)
        held = { method: activeMethod.id, settings: activeSettings, text: textOf(name, place), place: place,
                 id: session.deviceId, own: session.deviceName, keeps: session.keepsName }
    }
    function textOf(name, place) { return name.length > 0 ? Format.fill(qsTr("%1 on %2"), name, place) : place }
    // While it is away it may be called otherwise, and another one as it was.
    readonly property Connections heldName: Connections {
        target: controller.naming
        enabled: (controller.held.id || "").length > 0
        function onChanged() {
            const text = controller.textOf(controller.naming.told(controller.held.id, controller.held.own, controller.held.keeps), controller.held.place)
            if (text !== controller.held.text)
                controller.held = Object.assign({}, controller.held, { text: text })
        }
    }
    // A row of Recent: whose it is and where, or where alone.
    function placeOf(entry) { return textFor(methodById(entry.method), entry.settings) }

    // The session's state: release the method when a connection ends, remember
    // a successful one, and log every change.
    property string lastLinkState: "idle"
    readonly property Connections stateWatch: Connections {
        target: controller.session
        function onIdentityChanged() {
            if (controller.session.identityState !== Client.ConnectionSession.Reading)
                controller.nameActive()
        }
        function onStateChanged() {
            const state = controller.session.ready ? "ready" : controller.session.filesOnly ? "files-only"
                        : controller.session.connecting ? "connecting"
                        : controller.session.lastError.length > 0 ? "failed" : "idle"
            if (state === controller.lastLinkState)
                return
            const was = controller.lastLinkState
            const wasBusy = controller.lastLinkState === "ready" || controller.lastLinkState === "files-only"
                         || controller.lastLinkState === "connecting"
            controller.lastLinkState = state
            if (wasBusy && (state === "idle" || state === "failed")) {
                // A device was there until now: that is when it was there last.
                if (was !== "connecting" && controller.activeMethod)
                    controller.history.left(controller.activeMethod.id, controller.activeMethod.label(controller.activeSettings))
                controller.release()
                if (controller.reopening) {
                    controller.reopening = false
                    Qt.callLater(controller.again, true)
                }
            }
            const target = controller.activeText.length > 0 ? controller.activeText : qsTr("the device")
            const alone = controller.byItself
            if (state !== "connecting")
                controller.byItself = false
            if (state === "idle" || state === "failed")
                controller.lookAgain()
            if (state === "ready" || state === "files-only") {
                controller.openFailure = ""
                controller.givenUp = false
                if (controller.activeMethod)
                    controller.hold("")
                controller.rememberActive()
                // Of a device that comes and goes one line counts the times.
                if (!controller.searcher.repeats())
                    controller.logged(state === "files-only"
                        ? qsTr("Connected to %2. Telemetry is unavailable: %1").arg(controller.session.limitationText).arg(target)
                        : qsTr("Connected to %1").arg(target), false)
            }
            else if (alone) { /* one of many tries: Problems says that it is tried again */ }
            else if (state === "connecting") controller.logged(qsTr("Connecting to %1").arg(target), false)
            // SessionProblems reports session failures once, as a current problem
            // and a Log entry. Method.open() refusals above remain this controller's.
            else if (state === "failed") { /* reported by SessionProblems */ }
            else controller.logged(qsTr("Disconnected"), false)
        }
    }

    // At start: a connection given on the command line, else the last
    // successful one, else the first method. Selecting never connects.
    Component.onCompleted: {
        for (const method of methods)
            method.reopenRequested.connect(() => controller.reopen(method))
        const start = initialSelection.method ? initialSelection : history.last
        if (!(start && start.method && select(start.method, start.settings)) && methods.length > 0)
            select(methods[0].id, null)
        if (connectInitially)
            Qt.callLater(connectSelected)
    }
}
