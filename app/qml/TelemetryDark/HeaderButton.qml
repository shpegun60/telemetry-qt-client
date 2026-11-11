// A framed button that reads as a button on the dark header, with a clearly
// dimmed disabled state; `primary` marks the one main action. MIT.
import QtQuick
import QtQuick.Controls.Basic

Button {
    id: control
    property bool primary: false
    implicitHeight: 30
    leftPadding: 14
    rightPadding: 14
    contentItem: Label {
        text: control.text
        font.bold: control.primary
        color: control.enabled ? (control.primary ? "#06231d" : "#e8edf5") : "#6b7a8c"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 6
        color: !control.enabled ? "#1b2533"
             : control.primary ? (control.down ? "#4fb8a3" : "#6fd4bf")
             : (control.down ? "#33475f" : "#2a3c52")
        border.color: control.enabled ? (control.primary ? "#6fd4bf" : "#647f9e") : "#2a3646"
        border.width: 1
        // The focus ring sits outside the button, on the header, so it shows
        // on the teal primary fill as well.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: 9
            color: "transparent"
            border.width: 2
            border.color: "#6fd4bf"
            visible: control.visualFocus
        }
    }
}
