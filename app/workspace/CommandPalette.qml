// A locator over the host's existing Actions and Views, without another owner. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Popup {
    id: locator
    objectName: "commandPalette"
    required property QtObject commands
    required property QtObject views
    required property var hostWindow
    readonly property string query: search.text
    readonly property int resultCount: filteredEntries.length
    readonly property string currentKey: selectedKey
    readonly property bool currentAvailable: {
        const entry = entryFor(selectedKey)
        return !!entry && available(entry)
    }
    property alias currentIndex: results.currentIndex
    // Why the entry under the pointer, or the current one, cannot run.
    property string hoveredKey: ""
    readonly property string hoveredReason: reasonFor(hoveredKey)
    readonly property string currentReason: reasonFor(selectedKey)
    property string selectedKey: ""
    property bool activating: false
    property var pendingAction: null
    property string pendingView: ""
    // One line per entry, a control high: name, category, keys.
    readonly property int rowHeight: Type.controlHeight
    readonly property int searchHeight: Type.controlHeight + 2 * Type.tight
    readonly property int outerMargin: 2 * Type.groupSpacing
    // Found as placeOf() has it; at each place what can run stands before what can't, and the rest as the catalog has it.
    readonly property var foundEntries: {
        const words = query.trim().toLocaleLowerCase().split(/\s+/).filter(word => word.length > 0)
        const entries = commands.entries.concat(views.catalog)
        if (words.length === 0)
            return entries
        const found = Array.from({ length: 14 }, () => [])
        for (const entry of entries) {
            const place = placeOf(entry, words)
            if (place >= 0)
                found[2 * place + (available(entry) ? 0 : 1)].push(entry)
        }
        return [].concat(...found)
    }
    // Where nothing is found, the nearest by name, under a word that says so: "zmin" is Zoom in. None of them is
    // marked by itself, so Enter runs nothing that nobody chose.
    readonly property var nearEntries: {
        if (foundEntries.length > 0)
            return []
        const entries = commands.entries.concat(views.catalog)
        return PathFind.nearest(entries.map(entry => labelFor(entry).replace(/[\/.]/g, " ")), query.replace(/[\/.]/g, " ")).map(near => entries[near.at])
    }
    readonly property bool similar: nearEntries.length > 0
    readonly property var filteredEntries: similar ? nearEntries : foundEntries
    // With another text the first one is what is meant, not the one that was marked for the text before.
    readonly property string sought: query.trim()
    onSoughtChanged: selectedKey = ""

    parent: hostWindow.contentItem
    x: Math.max(outerMargin, Math.round((parent.width - width) / 2))
    // Flush under the header: the docks' titles stay whole.
    y: 0
    width: Math.min(Math.round(Type.bodyPixels * 48), Math.max(0, parent.width - 2 * outerMargin))
    height: Math.min(Math.max(0, parent.height - 2 * outerMargin),
                     2 * padding + searchHeight + 2 * Type.spacing + footer.implicitHeight
                     + Math.max(2 * rowHeight, Math.min(10, resultCount + (similar ? 1 : 0)) * rowHeight))
    padding: Type.groupSpacing
    modal: true
    dim: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition {}
    exit: Transition {}

    function labelFor(entry) {
        const text = entry.action ? entry.action.text : entry.title
        // Keep a literal &&, remove only mnemonic marks and old menu hints.
        return String(text || "").replace(/&&/g, "\u0000").replace(/&/g, "")
            .replace(/\u0000/g, "&").replace(/\t.*$/, "")
    }
    // Where an entry that is looked for belongs, -1 for nowhere. By one or two letters its name begins with them, a panel's
    // (0) before a command's (1). Else each word begins one of its name (2), or is in it (3), or in its category (4). One or
    // two letters in the middle of a name say little (5), and last is the reason why it is off (6). The step that Undo and
    // Redo name is not what they are called, and counts like the category. What acts at once and cannot be taken back
    // needs more letters before it stands where its name would put it.
    function placeOf(entry, words) {
        const step = entry.step || ""
        const name = (step.length > 0 ? labelFor(entry).replace(step, "") : labelFor(entry)).toLocaleLowerCase()
        const beside = (step + " " + entry.category).toLocaleLowerCase()
        const typed = words.join("").length
        const enough = typed >= (entry.needs || 0)
        if (enough && typed < 3 && words.length === 1 && name.startsWith(words[0]))
            return entry.viewKey ? 0 : 1
        const parts = name.split(/[\s\/.:…()-]+/)
        const begins = word => parts.some(part => part.startsWith(word))
        const within = word => begins(word) || (word.length > 2 && name.indexOf(word) >= 0)
        const near = word => within(word) || beside.indexOf(word) >= 0
        const any = word => near(word) || name.indexOf(word) >= 0
        const why = word => any(word) || (entry.reason || "").toLocaleLowerCase().indexOf(word) >= 0
        const way = [begins, within, near, any, why].findIndex(how => words.every(how))
        return way < 0 ? -1 : Math.max(way + 2, enough ? 0 : 5)
    }
    function available(entry) { return !entry.action || entry.action.enabled }
    function entryFor(key) { return filteredEntries.find(entry => entry.key === key) || null }
    function reasonFor(key) {
        const entry = entryFor(key)
        return entry && !available(entry) ? (entry.reason || "") : ""
    }
    function selectIndex(index, retainUnavailable = false) {
        if (index < 0 || index >= resultCount || (!retainUnavailable && !available(filteredEntries[index]))) {
            selectedKey = ""
            results.currentIndex = -1
            return
        }
        selectedKey = filteredEntries[index].key
        results.currentIndex = index
        results.positionViewAtIndex(index, ListView.Contain)
    }
    function syncSelection() {
        let index = filteredEntries.findIndex(entry => entry.key === selectedKey)
        if (index < 0 && !similar) index = filteredEntries.findIndex(entry => available(entry))
        selectIndex(index, true)
    }
    function moveSelection(step) {
        let index = filteredEntries.findIndex(entry => entry.key === selectedKey)
        if (index < 0) index = step > 0 ? -1 : resultCount
        for (index += step; index >= 0 && index < resultCount; index += step) {
            if (available(filteredEntries[index])) { selectIndex(index); return }
        }
    }
    function show() {
        if (activating) return false
        if (opened) {
            search.forceActiveFocus()
            search.selectAll()
            return true
        }
        paletteFocus.capture()
        search.text = ""
        selectedKey = ""
        hoveredKey = ""
        hostWindow.requestActivate()
        open()
        return true
    }
    function dismiss() {
        activation.stop()
        pendingAction = null
        pendingView = ""
        activating = false
        close()
    }
    function choose(key) {
        const entry = entryFor(key)
        if (!opened || activating || !entry || !available(entry)) return false
        pendingAction = entry.action || null
        pendingView = entry.viewKey || ""
        activating = true
        close()
        activation.restart()
        return true
    }
    function activateCurrent() {
        if (selectedKey.length === 0)
            syncSelection() // Enter came before the turn in which the mark follows the text
        return choose(selectedKey)
    }
    function shortcutOverride(event) {
        // A modal locator owns its keys; do not read or change the workspace
        // behind it. The opener may refocus this same query without clearing it.
        event.accepted = !(event.key === Qt.Key_P &&
            event.modifiers === (Qt.ControlModifier | Qt.ShiftModifier))
    }
    function keyPressed(event) {
        if (event.key === Qt.Key_Down) { moveSelection(1); event.accepted = true }
        else if (event.key === Qt.Key_Up) { moveSelection(-1); event.accepted = true }
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            activateCurrent(); event.accepted = true
        } else if (event.key === Qt.Key_Escape) { dismiss(); event.accepted = true }
    }
    onFilteredEntriesChanged: Qt.callLater(syncSelection)
    onOpened: {
        syncSelection()
        search.forceActiveFocus()
    }
    onClosed: paletteFocus.restore()

    // The closed popup restores its focus before the existing command chooses
    // a new target. Timer ownership cancels a queued dispatch if this UI dies.
    Timer {
        id: activation
        interval: 0
        onTriggered: {
            const action = locator.pendingAction
            const key = locator.pendingView
            locator.pendingAction = null
            locator.pendingView = ""
            locator.activating = false
            if (action) { if (action.enabled) action.trigger() }
            else if (key.length > 0) locator.views.show(key)
        }
    }

    // Above the docks it covers: the popover surface and a shadow under it.
    background: Item {
        Rectangle {
            x: 2
            y: 3
            width: parent.width
            height: parent.height
            radius: Type.radius
            color: Theme.shadow
            opacity: 0.6
        }
        Rectangle {
            anchors.fill: parent
            color: Theme.surface
            border.color: Theme.outline
            radius: Type.radius
        }
    }
    contentItem: ColumnLayout {
        spacing: Type.spacing
        Accessible.role: Accessible.Pane
        Accessible.name: qsTr("Command palette")
        TextField {
            id: search
            objectName: "commandPaletteSearch"
            Layout.fillWidth: true
            Layout.preferredHeight: locator.searchHeight
            placeholderText: qsTr("Type a command or panel name")
            selectByMouse: true
            Accessible.name: qsTr("Find a command or panel")
            KeyNavigation.tab: results
            KeyNavigation.backtab: results
            Keys.onShortcutOverride: event => locator.shortcutOverride(event)
            Keys.onPressed: event => locator.keyPressed(event)
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ListView {
                id: results
                objectName: "commandPaletteResults"
                anchors.fill: parent
                clip: true
                model: locator.filteredEntries
                activeFocusOnTab: true
                KeyNavigation.tab: search
                KeyNavigation.backtab: search
                Keys.onShortcutOverride: event => locator.shortcutOverride(event)
                Keys.onPressed: event => locator.keyPressed(event)
                ScrollBar.vertical: ScrollBar {}
                headerPositioning: ListView.OverlayHeader
                header: SimilarHeading {
                    objectName: "commandPaletteSimilar"
                    width: results.width
                    height: locator.similar ? locator.rowHeight : 0
                    visible: locator.similar
                    text: qsTr("No commands match “%1”. Similar:").arg(locator.query.trim())
                }
                delegate: ItemDelegate {
                    id: row
                    required property var modelData
                    objectName: "commandPaletteRow_" + modelData.key
                    width: results.width
                    height: locator.rowHeight
                    verticalPadding: 0
                    horizontalPadding: Type.padding
                    enabled: locator.available(modelData)
                    focusPolicy: Qt.NoFocus
                    readonly property string words: locator.labelFor(modelData)
                    // Why an entry is off; its category stays on the row.
                    readonly property string reason: enabled ? "" : (modelData.reason || "")
                    readonly property bool selected: locator.selectedKey === modelData.key
                    onClicked: locator.choose(modelData.key)
                    // The row entered may say so before the one that was left.
                    onHoveredChanged: {
                        if (hovered)
                            locator.hoveredKey = modelData.key
                        else if (locator.hoveredKey === modelData.key)
                            locator.hoveredKey = ""
                    }
                    Accessible.name: words
                    Accessible.description: [modelData.category, reason, shortcutText.nativeText]
                        .filter(function(part) { return part.length > 0 }).join(". ")
                    Accessible.selected: selected
                    ToolTip.visible: hovered && reason.length > 0
                    ToolTip.delay: 700
                    ToolTip.text: reason
                    // Public native sequence formatting only: disabled and no
                    // onActivated handler, so this adds no shortcut route.
                    Shortcut {
                        id: shortcutText
                        enabled: false
                        // An entry's own keys when its Action has none (Undo: the router's).
                        sequences: row.modelData.shortcut ? [row.modelData.shortcut]
                                 : row.modelData.action ? [row.modelData.action.shortcut] : []
                    }
                    background: Rectangle {
                        color: row.selected ? row.enabled ? Theme.stateSelected : Theme.stateSelectedInactive
                             : row.hovered ? Theme.stateHover : "transparent"
                        radius: Type.radius
                    }
                    contentItem: RowLayout {
                        spacing: Type.padding
                        Label {
                            objectName: "commandPaletteLabel_" + row.modelData.key
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.alignment: Qt.AlignBaseline
                            text: row.words
                            textFormat: Text.PlainText
                            color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                 : row.enabled ? Theme.textPrimary : Theme.textDisabled
                            elide: Text.ElideRight
                        }
                        Label {
                            objectName: "commandPaletteDetail_" + row.modelData.key
                            Layout.alignment: Qt.AlignBaseline
                            text: row.modelData.category
                            textFormat: Text.PlainText
                            color: row.selected && row.enabled ? Theme.selectedForeground : Theme.textMuted
                            font.pointSize: Type.caption
                        }
                        // A switch that is on says so after its words.
                        Label {
                            visible: text.length > 0
                            Layout.alignment: Qt.AlignBaseline
                            text: row.modelData.action && row.modelData.action.checkable && row.modelData.action.checked ? "✓" : ""
                            color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                 : row.enabled ? Theme.textPrimary : Theme.textDisabled
                        }
                        Label {
                            objectName: "commandPaletteShortcut_" + row.modelData.key
                            Layout.alignment: Qt.AlignBaseline
                            Layout.leftMargin: Type.groupSpacing - Type.padding
                            Layout.preferredWidth: Math.min(implicitWidth, locator.width * 0.24)
                            text: shortcutText.nativeText
                            color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                 : row.enabled ? Theme.textSecondary : Theme.textDisabled
                            font.pointSize: Type.caption
                            elide: Text.ElideRight
                            visible: text.length > 0
                        }
                    }
                }
            }
            ColumnLayout {
                objectName: "commandPaletteEmpty"
                visible: locator.resultCount === 0
                anchors.centerIn: parent
                width: parent.width - 2 * Type.padding
                spacing: Type.spacing
                Label {
                    Layout.fillWidth: true
                    text: qsTr("No commands match \u201c%1\u201d.").arg(locator.query.trim())
                    textFormat: Text.PlainText
                    color: Theme.textMuted
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
            }
        }
        // Under a hairline: the keys, or why the entry in question is off.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.outlineVariant
        }
        Label {
            id: footer
            objectName: "commandPaletteFooter"
            Layout.fillWidth: true
            topPadding: Type.tight
            text: locator.resultCount === 0 ? qsTr("Esc Close")
                : locator.hoveredReason.length > 0 ? locator.hoveredReason
                : locator.similar && locator.selectedKey.length === 0 ? qsTr("↓ Pick one   Esc Close")
                : !locator.currentAvailable ? (locator.currentReason.length > 0 ? locator.currentReason
                                                                                 : qsTr("Unavailable in the current state"))
                : qsTr("↑↓ Navigate   Enter Run   Esc Close")
            textFormat: Text.PlainText
            color: Theme.textMuted
            font.pointSize: Type.caption
            elide: Text.ElideRight
        }
    }
}
