// Recent projects as rows: the name, where it is and when it was opened, or
// "Not found"; a click opens it, × takes it off the list. The Start card, the
// Files section and "Open a project first" show them. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import "../connection/Format.js" as Format

ColumnLayout {
    id: rows
    // RecentProjects: {path, name, folder, time, found}, newest first.
    property QtObject projects: null
    property int shown: 5
    readonly property int count: repeater.count
    signal openRequested(string path)
    // The last one was removed with the keyboard, which has no place here now.
    signal emptied()
    spacing: 0
    // Removed with the keyboard: it goes on at the row that took the place.
    function focusRemove(index) {
        const row = repeater.itemAt(Math.min(index, repeater.count - 1))
        if (row)
            row.removeButton.forceActiveFocus(Qt.TabFocusReason)
        else
            rows.emptied()
    }
    // A project that opens takes these rows away, and a device's row may come
    // under the pointer: the second press of a double click stops here.
    SecondPress { id: secondPress }

    Repeater {
        id: repeater
        model: rows.projects ? rows.projects.entries.slice(0, rows.shown) : []
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            readonly property bool missing: modelData.found === false
            readonly property string when: Format.whenText(modelData.time)
            readonly property alias removeButton: remove
            objectName: "recentProject_" + index
            Layout.fillWidth: true
            text: missing ? qsTr("%1, not found, %2").arg(modelData.name).arg(modelData.folder)
                          : qsTr("%1, %2").arg(modelData.name).arg(modelData.folder)
            onClicked: {
                // Both asked for first: opening the project ends this row.
                const second = secondPress
                const place = mapToItem(Overlay.overlay, pressX, pressY)
                activated()
                second.expect(place)
            }
            onActivated: rows.openRequested(modelData.path)
            contentItem: RowLayout {
                spacing: Type.groupSpacing
                // The name whole up to about fourteen characters' room; the
                // folder gives way first, from its middle.
                Label {
                    Layout.alignment: Qt.AlignBaseline
                    Layout.preferredWidth: Math.min(implicitWidth, Type.bodyPixels * 14)
                    text: row.modelData.name
                    color: Theme.textPrimary
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
                Label {
                    objectName: "recentProjectWhere"
                    Layout.alignment: Qt.AlignBaseline
                    Layout.fillWidth: true
                    text: row.missing ? qsTr("Not found · %1").arg(row.modelData.folder) : row.modelData.folder
                    color: row.missing ? Theme.warning : Theme.textMuted
                    font.pointSize: Type.caption
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                }
                Label {
                    Layout.alignment: Qt.AlignBaseline
                    visible: !row.missing && row.when.length > 0
                    text: qsTr("· %1").arg(row.when)
                    color: Theme.textMuted
                    font.pointSize: Type.caption
                    textFormat: Text.PlainText
                }
                IconToolButton {
                    id: remove
                    objectName: "recentProjectRemove"
                    Layout.preferredWidth: Type.rowHeight
                    Layout.preferredHeight: Type.rowHeight
                    padding: Type.tight
                    iconName: "clear"
                    text: qsTr("Remove from the list")
                    opacity: row.hovered || row.framed || hovered || activeFocus ? 1 : 0
                    onClicked: {
                        if (activeFocus)
                            Qt.callLater(rows.focusRemove, row.index)
                        rows.projects.remove(row.modelData.path)
                    }
                    // Else Enter goes on to the row, which opens the project.
                    // Held down, it removes one: the next × is not pressed by it.
                    Keys.onPressed: event => event.accepted = event.isAutoRepeat && event.key === Qt.Key_Space
                    Keys.onReleased: event => event.accepted = event.isAutoRepeat && event.key === Qt.Key_Space
                    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) click() }
                    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) click() }
                }
            }
        }
    }
}
