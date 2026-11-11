// The Log: connection events and operation results, newest first. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TelemetryControls

Rectangle {
    id: panel
    required property ListModel model
    signal cleared()

    color: "#11151c"
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        RowLayout {
            Label { text: panel.model.count + " events, newest first"; color: "#9fb0c3"; Layout.fillWidth: true }
            HeaderButton { text: "Clear"; enabled: panel.model.count > 0; onClicked: panel.cleared() }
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
                spacing: 10
                Label { text: entry.time; color: "#8597ab"; font.family: "Consolas" }
                Label {
                    text: entry.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: entry.problem ? "#ffb4a8" : "#e8edf5"
                    Layout.fillWidth: true
                }
            }
        }
    }
}
