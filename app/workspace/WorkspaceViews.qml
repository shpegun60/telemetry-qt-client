// The window's existing docks, named once for its menus and navigation. MIT.
import QtQuick

QtObject {
    id: views
    objectName: "workspaceViews"
    required property var entries
    // The window's WorkspaceState: whether the arrangement in use has a place for a panel.
    required property var arrangement
    readonly property var panels: entries.filter(entry => !entry.advanced)
    readonly property var advancedPanels: entries.filter(entry => entry.advanced)
    // Showing a panel from the palette is idempotent; View's check marks still
    // toggle it. Both routes use the dock objects in this one registry.
    readonly property var catalog: entries.map(entry => ({
        key: "panel." + entry.key,
        category: qsTr("Panel"),
        title: entry.name,
        viewKey: entry.key
    }))

    function entry(key) {
        return entries.find(candidate => candidate.key === key) || null
    }
    function titleFor(key) {
        const found = entry(key)
        return found ? found.name : ""
    }
    function keys() {
        return entries.map(candidate => candidate.key)
    }
    function showDock(dock) {
        if (!dock)
            return false
        // An arrangement from before the panel was there: a tab beside the first
        // of its neighbours in sight, never a window of its own.
        const found = entries.find(candidate => candidate.dock === dock)
        if (found && found.beside && !arrangement.hasPlace(dock.uniqueName)) {
            const neighbour = found.beside.find(other => other.isOpen && !other.isFloating)
            if (neighbour)
                neighbour.addDockWidgetAsTab(dock)
        }
        dock.show()
        arrangement.orderTabs()
        dock.setAsCurrentTab()
        return dock.isOpen
    }
    function show(key) {
        const found = entry(key)
        return found ? showDock(found.dock) : false
    }
}
