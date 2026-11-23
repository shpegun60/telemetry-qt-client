// The project's problems as grouped warnings (LG-1, the designer's §7). The
// saved watched values waiting for a device are one line, "8 watched values
// wait for a device", their paths in its detail. When a device takes them a
// new line says what changed: "All 8 watched values found on Emulated
// device", or a warning, "5 of 8 found on Emulated device · 3 are not on
// it", and Problems then holds those 3 in place of the 8 until a device has
// them or they leave the Watchlist. The unavailable local documents are one
// line too, and a failed restore keeps its own words. Never a line per path,
// and never an old warning's words read as if it still held. MIT.
import QtQml

QtObject {
    id: owner
    // telemetry::ux::ProblemsModel and LogModel, and the ProjectPresentation.
    required property var problems
    required property var log
    required property var presentation
    // The device as the window names it: "Emulated device".
    property string deviceTitle: ""
    // The watched values' problem: "waiting" for a device, "missing" on the
    // one that took them, or none.
    property string watchState: ""
    // The device the missing values are not on.
    property string missingOn: ""

    readonly property string watchKey: "project.watch"
    readonly property string documentsKey: "project.documents"
    readonly property string restoreKey: "project.restore"
    readonly property string device: deviceTitle.length > 0 ? deviceTitle : qsTr("the device")

    function waitingWords(count) {
        return count === 1 ? qsTr("1 watched value waits for a device")
                           : qsTr("%L1 watched values wait for a device").arg(count)
    }
    function notOnWords(count, device) {
        return count === 1 ? qsTr("1 watched value is not on %1").arg(device)
                           : qsTr("%L1 watched values are not on %2").arg(count).arg(device)
    }
    function update() {
        const error = owner.presentation.error
        if (error.length > 0)
            owner.problems.raise(owner.restoreKey, 1, qsTr("Project"), error)
        else
            owner.problems.resolve(owner.restoreKey)
        const documents = owner.presentation.unavailableDocuments
        if (documents.length > 0)
            owner.problems.raise(owner.documentsKey, 1, qsTr("Project"),
                                 documents.length === 1 ? qsTr("1 local document is unavailable")
                                                        : qsTr("%L1 local documents are unavailable").arg(documents.length),
                                 "", documents)
        else if (owner.problems.has(owner.documentsKey))
            owner.problems.resolveWith(owner.documentsKey, qsTr("No local document is unavailable now"))
        const waiting = owner.presentation.waiting
        if (waiting.length > 0) {
            owner.problems.raise(owner.watchKey, 1, qsTr("Watch"), owner.waitingWords(waiting.length), "", waiting)
            owner.watchState = "waiting"
        } else if (owner.watchState === "waiting") {
            // No device took them, and they wait no more: the project changed.
            owner.problems.resolveWith(owner.watchKey,
                                       qsTr("The project changed: its watched values no longer wait for a device"))
            owner.watchState = ""
        }
    }
    // The waiting values were put on the device just admitted.
    function placed(found, total, missing) {
        if (owner.watchState !== "waiting")
            return
        if (missing.length === 0) {
            owner.problems.resolveWith(owner.watchKey, total === 1
                ? qsTr("The watched value was found on %1").arg(owner.device)
                : qsTr("All %L1 watched values found on %2").arg(total).arg(owner.device))
            owner.watchState = ""
            return
        }
        // A new line says what changed; Problems keeps what is left, in place.
        owner.log.record({
            severity: 1,
            source: qsTr("Watch"),
            text: missing.length === 1
                ? qsTr("%L1 of %L2 found on %3 · 1 is not on it").arg(found).arg(total).arg(owner.device)
                : qsTr("%L1 of %L2 found on %3 · %L4 are not on it").arg(found).arg(total).arg(owner.device).arg(missing.length),
            items: missing
        })
        owner.missingOn = owner.device
        owner.watchState = "missing"
        owner.problems.raise(owner.watchKey, 1, qsTr("Watch"), owner.notOnWords(missing.length, owner.missingOn), "", missing)
    }
    // Some of the missing values were found on a device or left the Watchlist.
    function lost(found, removed) {
        if (owner.watchState !== "missing")
            return
        const left = owner.presentation.notFound
        if (left.length > 0) {
            owner.problems.raise(owner.watchKey, 1, qsTr("Watch"), owner.notOnWords(left.length, owner.missingOn), "", left)
            return
        }
        owner.problems.resolveWith(owner.watchKey,
            found === 0 && removed === 0
                ? qsTr("The project changed: the watched values not on %1 are no longer looked for").arg(owner.missingOn)
            : removed === 0
                ? qsTr("The watched values not on %1 were found on %2").arg(owner.missingOn).arg(owner.device)
            : found === 0
                ? qsTr("The watched values not on %1 left the Watchlist").arg(owner.missingOn)
                : qsTr("The watched values not on %1 were found on %2 or left the Watchlist").arg(owner.missingOn).arg(owner.device))
        owner.watchState = ""
    }

    property Connections following: Connections {
        target: owner.presentation
        function onChanged() { owner.update() }
        function onWatchPlaced(found, total, missing) { owner.placed(found, total, missing) }
        function onNotFoundChanged(found, removed) { owner.lost(found, removed) }
    }
    Component.onCompleted: owner.update()
}
