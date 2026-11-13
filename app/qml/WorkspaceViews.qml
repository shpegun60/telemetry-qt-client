// The window's existing docks, named once for its menus and navigation. MIT.
import QtQuick

QtObject {
    id: views
    objectName: "workspaceViews"
    required property var entries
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
        dock.show()
        dock.setAsCurrentTab()
        return dock.isOpen
    }
    function show(key) {
        const found = entry(key)
        return found ? showDock(found.dock) : false
    }
}
