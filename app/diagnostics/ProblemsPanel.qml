// Problems: what is wrong now, errors first, each until its cause ends (the
// designer's spec, 13 November 2026). A row's glyph says how bad, in its
// colour only; the text stays the body's. A click selects a row and shows it
// whole - a grouped problem's list too, 20 paths then "and 12 more" (LG-1);
// double-click or Enter goes to the thing; a fix, when there is one,
// is a link on the current or hovered row. No toolbar, no Dismiss: a problem
// leaves when its cause does. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Rectangle {
    id: panel
    objectName: "problemsPanel"
    // telemetry::ux::ProblemsModel.
    required property var problems
    // The fix a problem offers, by its key: "Reconnect", "Retry", or "".
    property var fixFor: function(key) { return "" }

    signal goToRequested(string key)
    signal fixRequested(string key)

    color: Theme.surfaceWindow
    readonly property bool sourceShown: width >= 360
    readonly property real sourceWidth: Math.ceil(sourceMetrics.advanceWidth) + 4
    readonly property real sinceWidth: Math.ceil(sinceMetrics.advanceWidth) + 4
    TextMetrics { id: sourceMetrics; font.pointSize: Type.caption; text: qsTr("Connection") }
    TextMetrics { id: sinceMetrics; font.family: Type.fixedFamily; font.pointSize: Type.caption; text: "00:00:00" }

    function severityWord(severity) {
        return severity >= 2 ? qsTr("Error") : qsTr("Warning")
    }
    function focusList() {
        list.forceActiveFocus()
        if (list.currentIndex < 0 && list.count > 0)
            list.currentIndex = 0
    }
    function copyRows(rows) {
        Clipboard.setText(panel.problems.text(rows))
    }

    Accessible.role: Accessible.List
    Accessible.name: panel.problems.count === 0 ? qsTr("Problems, none")
        : qsTr("Problems, %1, %2")
            .arg(panel.problems.errorCount === 1 ? qsTr("1 error") : qsTr("%L1 errors").arg(panel.problems.errorCount))
            .arg(panel.problems.warningCount === 1 ? qsTr("1 warning") : qsTr("%L1 warnings").arg(panel.problems.warningCount))

    ListView {
        id: list
        objectName: "problemsList"
        anchors.fill: parent
        // The list takes Tab, so it says what the panel says.
        Accessible.role: Accessible.List
        Accessible.name: panel.Accessible.name
        clip: true
        model: panel.problems
        activeFocusOnTab: true
        keyNavigationEnabled: true
        currentIndex: -1
        ScrollBar.vertical: ScrollBar {}

        Keys.onReturnPressed: if (currentItem) panel.goToRequested(currentItem.key)
        Keys.onEnterPressed: if (currentItem) panel.goToRequested(currentItem.key)
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Home && count > 0) {
                currentIndex = 0
            } else if (event.key === Qt.Key_End && count > 0) {
                currentIndex = count - 1
            } else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_C && currentIndex >= 0) {
                panel.copyRows([currentIndex])
            } else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                if (currentItem)
                    menu.popupFor(currentItem, 16, currentItem.height)
            } else {
                return
            }
            event.accepted = true
        }

        delegate: ItemDelegate {
            id: row
            objectName: "problemRow"
            required property int index
            // The roles through the model: an ItemDelegate has a text of its own.
            required property var model
            readonly property string key: model.key
            readonly property int severity: model.severity
            readonly property string source: model.source
            readonly property string problemText: model.text
            // A grouped problem's list, shown under its line on the current row.
            readonly property string detail: model.detail
            readonly property string shownText: isCurrent && detail.length > 0 ? problemText + "\n" + detail : problemText
            readonly property string sinceText: model.sinceText

            readonly property bool isCurrent: ListView.isCurrentItem
            readonly property string fix: panel.fixFor(key)
            readonly property bool fixShown: fix.length > 0 && (isCurrent || hovered)
            width: ListView.view.width
            // One row-high line; the current row grows to show its whole text.
            implicitHeight: isCurrent ? Math.max(Type.rowHeight, content.implicitHeight + topPadding + bottomPadding)
                                      : Type.rowHeight
            highlighted: isCurrent
            leftPadding: Type.padding
            rightPadding: Type.padding
            topPadding: 2
            bottomPadding: 2
            // On a selected row the secondary words take the primary colour:
            // muted on the selection fill falls below 4.5:1.
            readonly property color secondaryColor: highlighted ? Theme.textPrimary : Theme.textMuted
            background: Rectangle {
                color: row.highlighted ? (list.activeFocus ? Theme.stateSelected : Theme.stateSelectedInactive)
                     : row.hovered ? Theme.stateHover : "transparent"
            }

            Accessible.name: qsTr("%1, %2, %3, since %4").arg(panel.severityWord(severity)).arg(source)
                .arg(isCurrent && detail.length > 0 ? problemText + ", " + detail.split("\n").join(", ") : problemText)
                .arg(sinceText)

            contentItem: RowLayout {
                id: content
                spacing: Type.padding
                ToolIcon {
                    Layout.preferredWidth: Type.iconSize
                    Layout.preferredHeight: Type.iconSize
                    Layout.alignment: row.isCurrent ? Qt.AlignTop : Qt.AlignVCenter
                    name: row.severity >= 2 ? "error" : "warning"
                    color: row.severity >= 2 ? Theme.error : Theme.warning
                    Accessible.ignored: true
                }
                Label {
                    objectName: "problemText"
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    textFormat: Text.PlainText
                    text: row.shownText
                    color: row.highlighted && list.activeFocus ? Theme.selectedForeground : Theme.textPrimary
                    elide: row.isCurrent ? Text.ElideNone : Text.ElideRight
                    wrapMode: row.isCurrent ? Text.Wrap : Text.NoWrap
                    // The words and a list of 20 paths and "and 12 more".
                    maximumLineCount: row.isCurrent ? 30 : 1
                }
                Label {
                    visible: panel.sourceShown
                    Layout.preferredWidth: panel.sourceWidth
                    Layout.leftMargin: Type.padding
                    Layout.alignment: Qt.AlignBaseline
                    font.pointSize: Type.caption
                    color: row.secondaryColor
                    elide: Text.ElideRight
                    text: row.source
                }
                // The fix replaces the time while it is offered.
                LinkButton {
                    objectName: "problemFix"
                    visible: row.fixShown
                    Layout.alignment: Qt.AlignBaseline
                    font.pointSize: Type.caption
                    text: row.fix
                    onClicked: panel.fixRequested(row.key)
                }
                Label {
                    visible: !row.fixShown
                    Layout.preferredWidth: panel.sinceWidth
                    Layout.leftMargin: Type.padding
                    Layout.alignment: Qt.AlignBaseline
                    font.family: Type.fixedFamily
                    font.pointSize: Type.caption
                    color: row.secondaryColor
                    text: row.sinceText
                }
            }
            ToolTip.visible: hovered && !panel.sourceShown
            ToolTip.delay: 600
            ToolTip.text: qsTr("%1 · %2").arg(row.source).arg(row.sinceText)

            onClicked: { list.currentIndex = index; list.forceActiveFocus() }
            onDoubleClicked: panel.goToRequested(key)
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: function(point) {
                    list.currentIndex = row.index
                    menu.popupFor(row, point.position.x, point.position.y)
                }
            }
        }

        Label {
            objectName: "problemsEmpty"
            anchors.centerIn: parent
            visible: list.count === 0
            color: Theme.textMuted
            text: qsTr("No problems.")
        }
    }

    Menu {
        id: menu
        objectName: "problemsMenu"
        property string key
        property string fix
        property string selectedText
        function popupFor(item, x, y) {
            key = item.key
            fix = panel.fixFor(item.key)
            selectedText = panel.problems.text([item.index])
            popup(item, x, y)
        }
        MenuItem {
            text: qsTr("&Go to\tEnter")
            font.bold: true
            onTriggered: panel.goToRequested(menu.key)
        }
        MenuItem {
            visible: menu.fix.length > 0
            enabled: visible
            height: visible ? implicitHeight : 0
            text: menu.fix
            onTriggered: panel.fixRequested(menu.key)
        }
        MenuSeparator {}
        MenuItem {
            objectName: "problemCopy"
            text: qsTr("&Copy\tCtrl+C")
            enabled: menu.selectedText.length > 0
            onTriggered: Clipboard.setText(menu.selectedText)
        }
        MenuItem {
            text: qsTr("Copy &all")
            onTriggered: panel.copyRows([])
        }
        onClosed: list.forceActiveFocus()
    }
}
