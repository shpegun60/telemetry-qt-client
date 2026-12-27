// The runs of a recording as the rows of a list that is open. RecordedTraces.runs
// is another list every three seconds while the run shown is written, and a view
// over it began anew each time: its mark went to the newest run, its place to the
// top, and Enter or a click took another run than the one it was meant for. Here a
// run is one row for as long as it is there. Its words change in place; others
// come and go around it, and the view stays where it is. MIT.
import QtQuick

QtObject {
    id: rows
    required property var history
    // Whether a run is among them, by RecordedTraces.runs' entry and its index.
    property var takes: function(run, index) { return true }
    // The view over them: what is at its top stays there as rows come above it.
    property ListView view: null
    // Whether they are looked at: a list that is closed is not kept up to date.
    property bool active: true
    onActiveChanged: if (active) follow()
    // {key, title, detail, tooltip, unclean}
    readonly property ListModel model: ListModel {}

    // The run's index in history.runs now; -1 when it is there no more.
    function indexOf(key) {
        const runs = history.runs
        for (let i = 0; i < runs.length; ++i)
            if (runs[i].key === key)
                return i
        return -1
    }
    // The row of a run; -1 without one.
    function rowOf(key) { return shown.findIndex(function(row) { return row.key === key }) }
    function keyAt(row) { return row >= 0 && row < shown.length ? shown[row].key : "" }

    // The rows as the model has them, to compare without asking it.
    property var shown: []
    function follow() {
        if (!active)
            return
        const next = [], runs = history.runs
        for (let i = 0; i < runs.length; ++i) {
            const run = runs[i]
            if (takes(run, i))
                next.push({ key: run.key, title: run.title, detail: run.detail, tooltip: run.tooltip, unclean: run.unclean === true })
        }
        const top = view && view.visible ? view.indexAt(1, view.contentY + 1) : -1
        const held = top >= 0 ? view.itemAtIndex(top) : null
        const heldKey = held ? keyAt(top) : "", below = held ? view.contentY - held.y : 0
        const now = shown
        const wanted = new Set(next.map(function(row) { return row.key }))
        for (let i = now.length - 1; i >= 0; --i)
            if (!wanted.has(now[i].key)) {
                model.remove(i)
                now.splice(i, 1)
            }
        if (now.length === 0) {
            model.append(next)
            shown = next
            return
        }
        let moved = false
        for (let i = 0; i < next.length; ++i) {
            const row = next[i]
            if (i >= now.length || now[i].key !== row.key) {
                const from = now.findIndex(function(other, at) { return at > i && other.key === row.key })
                moved = true
                if (from < 0) {
                    model.insert(i, row)
                    now.splice(i, 0, row)
                    continue
                }
                model.move(from, i, 1)
                now.splice(i, 0, now.splice(from, 1)[0])
            }
            if (["title", "detail", "tooltip", "unclean"].some(function(word) { return now[i][word] !== row[word] })) {
                model.set(i, row)
                now[i] = row
            }
        }
        if (!moved || heldKey.length === 0 || view.moving)
            return
        view.forceLayout()
        const again = view.itemAtIndex(rowOf(heldKey))
        if (again)
            view.contentY = Math.min(again.y + below, Math.max(view.originY, view.originY + view.contentHeight - view.height))
    }
    // One signal says of the runs and of the one shown.
    property Connections changes: Connections {
        target: rows.history
        function onRunsChanged() { rows.follow() }
    }
    Component.onCompleted: follow()
}
