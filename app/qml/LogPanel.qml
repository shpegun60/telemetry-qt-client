// The Log: every event, newest first - history, where Problems is what to act
// on (the designer's spec, 13 November 2026). One header line: how many
// events are shown, a filter, how bad at least, and Copy, Save as… and Clear
// as pictograms. A row: its time, its glyph, where it came from, its words;
// the current row shows them whole. New events never move what is being
// read further down. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Rectangle {
    id: panel
    objectName: "logPanel"
    // telemetry::ux::LogModel and the LogFilterModel over it.
    required property var log
    required property var shown

    // Save as…: the host asks where, then calls log.saveTo(file, rows).
    signal saveRequested(string capturedText, string title)

    color: Theme.surfaceWindow
    readonly property bool filtered: shown.text.length > 0 || shown.minimumSeverity > 0
    readonly property bool narrow: width < 360
    readonly property real timeWidth: Math.ceil(timeMetrics.advanceWidth) + 2
    readonly property real sourceWidth: Math.ceil(sourceMetrics.advanceWidth) + 4
    TextMetrics { id: timeMetrics; font.family: Type.fixedFamily; font.pointSize: Type.caption; text: "00:00:00" }
    TextMetrics { id: sourceMetrics; font.pointSize: Type.caption; text: qsTr("Connection") }

    function shownRows() { return panel.shown.sourceRows() }
    function currentText() {
        return list.currentIndex >= 0
            ? panel.log.text([panel.shown.mapToSource(panel.shown.index(list.currentIndex, 0)).row]) : ""
    }
    function copyCurrent() {
        if (list.currentIndex >= 0)
            Clipboard.setText(currentText())
    }
    function copyShown() { Clipboard.setText(panel.log.text(panel.shownRows())) }
    function save() {
        panel.saveRequested(panel.log.text(panel.shownRows()), panel.filtered
            ? qsTr("Save %1 of %2 events").arg(list.count).arg(panel.log.count)
            : qsTr("Save the log"))
    }
    function focusFilter() { filter.forceActiveFocus(); filter.selectAll() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            objectName: "logHeader"
            Layout.fillWidth: true
            Layout.leftMargin: Type.padding
            Layout.rightMargin: Type.tight
            Layout.topMargin: Type.tight
            Layout.bottomMargin: Type.tight
            spacing: Type.padding
            Label {
                objectName: "logCount"
                visible: !panel.narrow
                font.pointSize: Type.caption
                color: Theme.textMuted
                text: panel.filtered ? qsTr("%L1 of %L2").arg(list.count).arg(panel.log.count)
                    : panel.log.count === 1 ? qsTr("1 event") : qsTr("%L1 events").arg(panel.log.count)
            }
            TextField {
                id: filter
                objectName: "logFilter"
                Layout.fillWidth: true
                Layout.minimumWidth: 60
                placeholderText: qsTr("Filter (Ctrl+F)")
                text: panel.shown.text
                onTextEdited: panel.shown.text = text
                Keys.onEscapePressed: function(event) {
                    // Esc clears the filter; a second Esc goes back to the list.
                    if (text.length > 0) {
                        text = ""
                        panel.shown.text = ""
                    } else {
                        list.forceActiveFocus()
                    }
                    event.accepted = true
                }
            }
            ComboBox {
                id: severity
                objectName: "logSeverity"
                textRole: "label"
                valueRole: "minimum"
                model: [
                    { label: panel.narrow ? qsTr("All") : qsTr("All events"), minimum: 0 },
                    { label: panel.narrow ? qsTr("Warnings") : qsTr("Warnings and errors"), minimum: 1 },
                    { label: panel.narrow ? qsTr("Errors") : qsTr("Errors only"), minimum: 2 }
                ]
                currentIndex: panel.shown.minimumSeverity
                onActivated: panel.shown.minimumSeverity = currentValue
                // Keep the selected level visible, including the indicator. The
                // filter yields the remaining room; the count hides in a narrow dock.
                Layout.preferredWidth: implicitWidth
                Layout.minimumWidth: implicitWidth
                Accessible.name: qsTr("Show")
            }
            IconToolButton {
                objectName: "logCopy"
                iconName: "copy"
                text: qsTr("Copy the selected events")
                shortcutText: qsTr("Ctrl+C")
                enabled: list.currentIndex >= 0
                onClicked: panel.copyCurrent()
            }
            IconToolButton {
                objectName: "logSave"
                iconName: "save"
                text: qsTr("Save the shown events as…")
                enabled: list.count > 0
                onClicked: panel.save()
            }
            IconToolButton {
                objectName: "logClear"
                iconName: "clear"
                text: qsTr("Clear the log")
                enabled: panel.log.count > 0
                onClicked: panel.log.clear()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.outlineVariant
        }

        ListView {
            id: list
            objectName: "logView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: panel.shown
            activeFocusOnTab: true
            keyNavigationEnabled: true
            currentIndex: -1
            ScrollBar.vertical: ScrollBar {}

            // ListView tracks the current and visible items through model
            // inserts itself; an extra row/index offset would move them twice.

            Keys.onPressed: function(event) {
                const control = event.modifiers & Qt.ControlModifier
                if (control && event.key === Qt.Key_C) {
                    panel.copyCurrent()
                } else if (control && event.key === Qt.Key_F) {
                    panel.focusFilter()
                } else if (event.key === Qt.Key_Home && count > 0) {
                    currentIndex = 0
                } else if (event.key === Qt.Key_End && count > 0) {
                    currentIndex = count - 1
                } else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                    if (currentItem)
                        menu.popup(currentItem, 16, currentItem.height)
                } else {
                    return
                }
                event.accepted = true
            }

            delegate: ItemDelegate {
                id: entry
                objectName: "logRow"
                required property int index
                // The roles through the model: an ItemDelegate has a text of its own.
                required property var model
                readonly property int severity: model.severity
                readonly property string source: model.source
                readonly property string words: model.text
                readonly property string timeText: model.timeText
                readonly property bool isCurrent: ListView.isCurrentItem

                width: ListView.view.width
                implicitHeight: Math.max(Type.rowHeight, line.implicitHeight + 6)
                highlighted: isCurrent
                palette.highlight: list.activeFocus ? Theme.stateSelected : Theme.stateSelectedInactive
                leftPadding: Type.padding
                rightPadding: Type.padding
                topPadding: 3
                bottomPadding: 3
                Accessible.name: qsTr("%1, %2, %3, %4").arg(timeText)
                    .arg(severity >= 2 ? qsTr("Error") : severity === 1 ? qsTr("Warning") : qsTr("Info"))
                    .arg(source).arg(words)

                contentItem: RowLayout {
                    id: line
                    spacing: Type.padding
                    Label {
                        Layout.preferredWidth: panel.timeWidth
                        Layout.alignment: Qt.AlignTop
                        font.family: Type.fixedFamily
                        font.pointSize: Type.caption
                        color: Theme.textMuted
                        text: entry.timeText
                    }
                    // Info is muted: the info blue already means a changed value.
                    ToolIcon {
                        Layout.preferredWidth: Type.iconSize
                        Layout.preferredHeight: Type.iconSize
                        Layout.alignment: Qt.AlignTop
                        name: entry.severity >= 2 ? "error" : entry.severity === 1 ? "warning" : "info"
                        color: entry.severity >= 2 ? Theme.error : entry.severity === 1 ? Theme.warning : Theme.textMuted
                        Accessible.ignored: true
                    }
                    Label {
                        visible: !panel.narrow
                        Layout.preferredWidth: panel.sourceWidth
                        Layout.alignment: Qt.AlignTop
                        font.pointSize: Type.caption
                        color: Theme.textSecondary
                        elide: Text.ElideRight
                        text: entry.source
                    }
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: entry.words
                        color: entry.highlighted && list.activeFocus ? Theme.selectedForeground : Theme.textPrimary
                        elide: entry.isCurrent ? Text.ElideNone : Text.ElideRight
                        wrapMode: entry.isCurrent ? Text.Wrap : Text.NoWrap
                        maximumLineCount: entry.isCurrent ? 8 : 1
                    }
                }
                onClicked: { list.currentIndex = index; list.forceActiveFocus() }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: function(point) {
                        list.currentIndex = entry.index
                        menu.popup(entry, point.position.x, point.position.y)
                    }
                }
            }

            // Nothing to show: none yet, none matching the words, or none
            // as bad as asked.
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, implicitWidth)
                visible: list.count === 0
                spacing: Type.tight
                Label {
                    objectName: "logEmpty"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: Theme.textMuted
                    text: panel.log.count === 0 ? qsTr("No events yet.")
                        : panel.shown.text.length > 0 ? qsTr("No events match “%1”.").arg(panel.shown.text)
                        : panel.shown.minimumSeverity >= 2 ? qsTr("No errors among %L1 events.").arg(panel.log.count)
                        : qsTr("No warnings or errors among %L1 events.").arg(panel.log.count)
                }
                LinkButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: panel.log.count > 0 && panel.shown.text.length > 0
                    text: qsTr("Clear the filter")
                    onClicked: { filter.text = ""; panel.shown.text = "" }
                }
            }
        }
    }

    Menu {
        id: menu
        objectName: "logMenu"
        property string selectedText: ""
        onAboutToShow: selectedText = panel.currentText()
        MenuItem {
            objectName: "logContextCopy"
            text: qsTr("&Copy\tCtrl+C")
            enabled: menu.selectedText.length > 0
            onTriggered: Clipboard.setText(menu.selectedText)
        }
        MenuItem { text: qsTr("Copy all &shown"); enabled: list.count > 0; onTriggered: panel.copyShown() }
        MenuSeparator {}
        MenuItem { text: qsTr("&Save as…"); enabled: list.count > 0; onTriggered: panel.save() }
        MenuItem { text: qsTr("C&lear"); enabled: panel.log.count > 0; onTriggered: panel.log.clear() }
        onClosed: list.forceActiveFocus()
    }
}
