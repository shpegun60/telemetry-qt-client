// The Log: connection events and operation results, newest first. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls

Rectangle {
    id: panel
    required property ListModel model
    signal cleared()

    color: Theme.surfaceWindow
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Type.padding
        RowLayout {
            Label {
                text: qsTr("%n event(s), newest first", "", panel.model.count)
                color: Theme.textSecondary
                Layout.fillWidth: true
            }
            HeaderButton { text: qsTr("Clear"); enabled: panel.model.count > 0; onClicked: panel.cleared() }
        }
        ListView {
            objectName: "logView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: panel.model
            ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: entry
                required property string time
                required property string text
                required property bool problem
                width: ListView.view.width
                spacing: Type.groupSpacing
                Label { text: entry.time; color: Theme.textMuted; font.family: Type.fixedFamily }
                Label {
                    text: entry.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: entry.problem ? Theme.error : Theme.textPrimary
                    Layout.fillWidth: true
                }
            }
        }
    }
}
