import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

ApplicationWindow {
    objectName: "historyPrototypeWindow"
    width: 960
    height: 570
    visible: true
    color: Theme.surfaceWindow
    title: qsTr("Recorded history")
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Type.groupSpacing * 2
        spacing: Type.groupSpacing
        Label {
            text: qsTr("Recorded history")
            font.pointSize: Type.heading
            font.weight: Type.headingWeight
            color: Theme.textPrimary
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("Run 12 | host arrival time")
            color: Theme.textSecondary
            font.pointSize: Type.caption
            wrapMode: Text.Wrap
        }
        HistoryPlot {
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceKey: "run12.voltage"
            seriesName: qsTr("Supply voltage")
            valueUnit: qsTr("V")
            xMinimum: 0
            xMaximum: 10
            yMinimum: -1.4
            yMaximum: 1.4
        }
    }
}
