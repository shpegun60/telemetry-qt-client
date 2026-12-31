// WriteToDevice over stand-ins for the transfers, the session and the viewers:
// a write ends when a check says so, in any order, and what was asked of the
// transfers is written down in `asked`. Nothing is sent anywhere. MIT.
import QtQuick
import TelemetryClient

Item {
    id: fixture
    property alias writer: writer
    property var asked: []
    // The copies whose tabs are open: their name, and what their record says.
    property var tabs: ({})

    function write(name) {
        writer.start(viewerOf(name))
    }
    function ask(name) {
        writer.ask(viewerOf(name))
    }
    // As a press on Write to the device would, whether it is grey or not.
    function acceptAnyway() {
        for (const dialog of writer.data)
            if (dialog.objectName === "writeToDeviceQuestion")
                dialog.accept()
    }
    function open(name, label) {
        const next = Object.assign({}, tabs)
        next[name] = { deviceConnected: true,
                       content: { localFile: "copies/" + name, devicePath: "/cfg/" + name, modified: false, editing: false, loaded: true, size: 9, referenceDiffers: 3,
                                  live: null, hasReference: label.length > 0, referenceLabel: label,
                                  history: { noteIrreversible: function(words) {} } } }
        tabs = next
    }
    function closeTab(name) {
        const next = Object.assign({}, tabs)
        delete next[name]
        tabs = next
    }
    function viewerOf(name) {
        return tabs[name] !== undefined ? tabs[name] : null
    }
    // The running write of that copy ends so.
    function end(name, outcome, state, words) {
        for (let row = transfers.rows.length - 1; row >= 0; --row) {
            const job = transfers.rows[row]
            if (job.file !== "copies/" + name || job.outcome !== 0)
                continue
            job.outcome = outcome
            transfers.finished(row, state, words)
            return true
        }
        return false
    }
    // "Write anyway" on its row in Transfers.
    function retryRow(name) {
        for (let row = transfers.rows.length - 1; row >= 0; --row)
            if (transfers.rows[row].file === "copies/" + name)
                return transfers.retry(row, true)
        return false
    }
    // As a press on the question's button would, whether it is grey or not.
    function answerAnyway(name) {
        const job = transfers.rows.filter(row => row.file === "copies/" + name).pop()
        writer.writeAgain({ id: job.id, localFile: job.file, devicePath: "/cfg/" + name, outcome: job.outcome,
                            connection: writer.connectionNumber, project: writer.projectFolder })
    }
    function clearRows() { transfers.rows = transfers.rows.filter(job => job.outcome === 0) }
    function disconnect() { session.ready = false }
    // The device says which one it is, or does not.
    function names(id) { session.deviceId = id }
    function lock(on) { session.details.allowMutations = !on }
    // Another connection, to the same device or to another one.
    function connectAgain() {
        ++transfers.connection
        session.ready = true
    }

    QtObject {
        id: transfers
        property var rows: []
        property int last: 0
        property int connection: 1
        signal finished(int row, int state, string result)
        function rowCount() { return rows.length }
        function localFileAt(row) { return rows[row] ? rows[row].file : "" }
        function outcomeAt(row) { return rows[row] ? rows[row].outcome : 0 }
        function idAt(row) { return rows[row] ? rows[row].id : "" }
        function rowOfId(id) { return rows.findIndex(job => job.id === id) }
        function upload(path, index, file, folder, overwrite, viewer) {
            rows = rows.concat([{ id: String(++last), file: file, outcome: 0, connection: connection }])
            fixture.asked.push("write " + file.substring(7))
            return rows.length - 1
        }
        // Refused as DeviceFileTransfers does it: another connection's row.
        function retry(row, overwrite) {
            const job = rows[row]
            if (!session.ready || job.connection !== connection) {
                fixture.asked.push("refused " + job.file.substring(7))
                return false
            }
            job.outcome = 0
            fixture.asked.push("again " + job.file.substring(7))
            return true
        }
    }
    QtObject {
        id: session
        property bool ready: true
        property string deviceId: "BENCH-1"
        function protocolFile(path) { return false }
        property bool filesOnly: false
        // The provider's part: whether changes are allowed.
        readonly property QtObject details: QtObject { property bool allowMutations: true }
    }
    QtObject {
        id: files
        function indexOfPath(path) { return path }
        readonly property bool loading: false
        function fileAt(index) { return { path: index, fileIndex: 3, writable: true, sizeKnown: true, size: 9 } }
        function formatSize(bytes) { return String(bytes) }
    }
    WriteToDevice {
        id: writer
        transfers: transfers
        files: files
        session: session
        provider: session
        viewerFiles: files
        onDeviceVersionRequested: devicePath => fixture.asked.push("open " + devicePath)
        viewerFor: localFile => fixture.viewerOf(localFile.substring(7))
    }
}
