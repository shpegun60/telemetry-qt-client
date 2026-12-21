// Watched values the device reads outside its own declared range, as one
// grouped warning in Problems (VL-3 V1, the designer's §10): "3 watched
// values are outside their device's range", their paths in its detail. It
// is raised as soon as one is out and resolved only when none has been for
// 2 s, so a value hovering at a bound neither toggles the status bar's count
// nor moves the problem's time. The user's own Limits are a view setting and
// stay in the Watchlist. MIT.
import QtQuick

Item {
    id: owner
    // telemetry::ux::ProblemsModel, and the device's provider with its
    // watchRangeBeyond: the watched paths past their range, in Watchlist order.
    required property var problems
    required property var provider
    // How long none must be out before the problem resolves.
    property int holdMs: 2000

    readonly property string key: "watch.range"
    readonly property var beyond: provider && provider.watch && provider.watch.limits ? provider.watch.limits.rangeBeyond : []

    function words(count) {
        return count === 1 ? qsTr("1 watched value is outside its device's range")
                           : qsTr("%L1 watched values are outside their device's range").arg(count)
    }
    // The list last raised: the provider says its state often, the problem
    // changes only when the paths do.
    property string raised: ""
    function update() {
        if (beyond.length > 0) {
            hold.stop()
            const list = Array.prototype.join.call(beyond, "\n")
            if (list !== owner.raised || !owner.problems.has(owner.key)) {
                owner.raised = list
                owner.problems.raise(owner.key, 1, qsTr("Watch"), owner.words(beyond.length), "device", beyond)
            }
        } else if (owner.problems.has(owner.key) && !hold.running) {
            hold.restart()
        }
    }
    onBeyondChanged: update()
    Component.onCompleted: update()
    Timer {
        id: hold
        objectName: "rangeProblemsHold"
        interval: owner.holdMs
        onTriggered: {
            if (owner.beyond.length === 0) {
                owner.raised = ""
                owner.problems.resolve(owner.key)
            }
        }
    }
}
