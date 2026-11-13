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
    property string selectedKey: ""
    property bool activating: false
    property var pendingAction: null
    property string pendingView: ""
    readonly property int rowHeight: Math.ceil(Type.bodyPixels * (1 + 1 / Type.ratio) + 2 * Type.tight)
    readonly property int searchHeight: Type.controlHeight + 2 * Type.tight
    readonly property int outerMargin: 2 * Type.groupSpacing
    readonly property var filteredEntries: {
        const words = query.trim().toLocaleLowerCase().split(/\s+/).filter(word => word.length > 0)
        const entries = commands.entries.concat(views.catalog)
        return entries.filter(entry => {
            const text = (labelFor(entry) + " " + entry.category + " " + (entry.reason || "")).toLocaleLowerCase()
            return words.every(word => text.indexOf(word) >= 0)
        })
    }

    parent: hostWindow.contentItem
    x: Math.max(outerMargin, Math.round((parent.width - width) / 2))
    y: outerMargin
    width: Math.min(Math.round(Type.bodyPixels * 48), Math.max(0, parent.width - 2 * outerMargin))
    height: Math.min(Math.max(0, parent.height - 2 * outerMargin),
                     2 * padding + searchHeight + 2 * Type.spacing + footer.implicitHeight
                     + Math.max(2 * rowHeight, Math.min(10, resultCount) * rowHeight))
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
    function available(entry) { return !entry.action || entry.action.enabled }
    function entryFor(key) { return filteredEntries.find(entry => entry.key === key) || null }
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
        if (index < 0) index = filteredEntries.findIndex(entry => available(entry))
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
    function activateCurrent() { return choose(selectedKey) }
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

    background: Rectangle {
        color: Theme.surfaceWindow
        border.color: Theme.outline
        radius: Type.radius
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
                    readonly property string detail: modelData.reason || modelData.category
                    readonly property bool selected: locator.selectedKey === modelData.key
                    onClicked: locator.choose(modelData.key)
                    Accessible.name: words
                    Accessible.description: modelData.category + ". " + detail + " " + shortcutText.nativeText
                    Accessible.selected: selected
                    ToolTip.visible: hovered && detail.length > 0
                    ToolTip.text: qsTr("%1\n%2").arg(words).arg(detail)
                    // Public native sequence formatting only: disabled and no
                    // onActivated handler, so this adds no shortcut route.
                    Shortcut {
                        id: shortcutText
                        enabled: false
                        sequences: row.modelData.action ? [row.modelData.action.shortcut] : []
                    }
                    background: Rectangle {
                        color: row.selected ? row.enabled ? Theme.stateSelected : Theme.stateSelectedInactive
                             : row.hovered ? Theme.stateHover : "transparent"
                        radius: Type.radius
                    }
                    contentItem: RowLayout {
                        spacing: Type.padding
                        Label {
                            Layout.preferredWidth: Type.iconSize
                            text: row.modelData.action && row.modelData.action.checkable && row.modelData.action.checked ? "✓" : ""
                            color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                 : row.enabled ? Theme.textPrimary : Theme.textDisabled
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 0
                            Label {
                                objectName: "commandPaletteLabel_" + row.modelData.key
                                Layout.fillWidth: true
                                text: row.words
                                textFormat: Text.PlainText
                                color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                     : row.enabled ? Theme.textPrimary : Theme.textDisabled
                                elide: Text.ElideRight
                            }
                            Label {
                                objectName: "commandPaletteDetail_" + row.modelData.key
                                Layout.fillWidth: true
                                text: row.detail
                                textFormat: Text.PlainText
                                color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                     : row.enabled ? Theme.textSecondary : Theme.textDisabled
                                font.pointSize: Type.caption
                                elide: Text.ElideRight
                            }
                        }
                        Label {
                            objectName: "commandPaletteShortcut_" + row.modelData.key
                            Layout.preferredWidth: Math.min(implicitWidth, locator.width * 0.24)
                            text: shortcutText.nativeText
                            color: row.selected ? row.enabled ? Theme.selectedForeground : Theme.textSecondary
                                 : row.enabled ? Theme.textMuted : Theme.textDisabled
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
                    text: qsTr("No matching commands")
                    color: Theme.textPrimary
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Try another name.")
                    color: Theme.textSecondary
                    font.pointSize: Type.caption
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
            }
        }
        Label {
            id: footer
            Layout.fillWidth: true
            text: locator.resultCount === 0 ? qsTr("Esc Close") : !locator.currentAvailable
                ? qsTr("Unavailable in the current state · Esc Close") : qsTr("↑↓ Navigate   Enter Run   Esc Close")
            color: Theme.textMuted
            font.pointSize: Type.caption
            wrapMode: Text.Wrap
        }
    }
}
