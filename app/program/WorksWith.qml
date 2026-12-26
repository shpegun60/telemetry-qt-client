// Which firmware a program works with: the same question and the same words on both tabs. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "Words.js" as Words

GridLayout {
    id: ask
    property string firmware: ""
    property bool only: false
    // Both answers beside each other, where there is room.
    property bool beside: false
    signal chosen(bool only)
    readonly property alias first: any.button
    readonly property alias second: one.button
    columns: beside ? 2 : 1
    columnSpacing: Type.sectionSpacing
    rowSpacing: 0

    component Way: ColumnLayout {
        id: way
        property string words
        property string why
        property bool on
        readonly property alias button: choice
        spacing: 0
        Layout.fillWidth: true
        Layout.preferredWidth: 10
        Layout.alignment: Qt.AlignTop
        RadioButton {
            id: choice
            objectName: way.objectName + "_button"
            text: way.words
            leftPadding: 0
            Layout.fillWidth: true
            ButtonGroup.group: ways
            Binding on checked { value: way.on }
            onToggled: if (checked) ask.chosen(way === one)
            Accessible.description: way.why
        }
        Label {
            text: way.why
            textFormat: Text.PlainText
            color: Theme.textSecondary
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Layout.leftMargin: Type.checkSize + Type.spacing
            Layout.topMargin: -2
            Accessible.ignored: true
            TapHandler { onTapped: if (!choice.checked) choice.click() }
        }
    }
    ButtonGroup { id: ways }
    Way {
        id: any
        objectName: "anyFirmware"
        words: qsTr("Any firmware")
        on: !ask.only
        why: qsTr("Still runs after a firmware change; shows what is missing. Cannot see that a unit changed.")
    }
    Way {
        id: one
        objectName: "onlyFirmware"
        words: Words.onlyFirmware(ask.firmware)
        on: ask.only
        why: qsTr("Refuses any other firmware: update the program after each new one. Finds wrong names in C++.")
        // What is compared is the description, not the number.
        ToolTip.visible: button.hovered || button.visualFocus
        ToolTip.delay: 700
        ToolTip.text: ask.firmware.length > 0 ? qsTr("Firmware %1, and any other that describes the same values").arg(ask.firmware)
                                              : qsTr("This firmware, and any other that describes the same values")
    }
}
