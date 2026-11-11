// A framed button that reads as a button on the dark header, with a clearly
// dimmed disabled state. `tone`: "neutral", "primary" (the one main action) or
// "warning" (a state the user should notice, such as changes allowed). MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic

Basic.Button {
    id: control
    property bool primary: false
    property string tone: primary ? "primary" : "neutral"
    implicitHeight: 30
    leftPadding: 14
    rightPadding: 14
    contentItem: Label {
        text: control.text
        font.bold: control.tone === "primary"
        color: !control.enabled ? "#6b7a8c" : control.tone === "primary" ? "#06231d" : "#e8edf5"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 6
        color: !control.enabled ? "#1b2533"
             : control.tone === "primary" ? (control.down ? "#4fb8a3" : "#6fd4bf")
             : control.tone === "warning" ? (control.down ? "#6b4a17" : "#5a3d12")
             : (control.down ? "#33475f" : "#2a3c52")
        border.color: !control.enabled ? "#2a3646" : control.tone === "primary" ? "#6fd4bf"
                    : control.tone === "warning" ? "#e0a84a" : "#647f9e"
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
