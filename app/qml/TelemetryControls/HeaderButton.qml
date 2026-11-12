// A framed button that reads as a button on the dark header, with a clearly
// dimmed disabled state. `tone`: "neutral", "primary" (the one main action) or
// "warning" (a state the user should notice, such as changes allowed). MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import Telemetry.UX

Basic.Button {
    id: control
    property bool primary: false
    property string tone: primary ? "primary" : "neutral"
    implicitHeight: Type.controlHeight
    // The height is the control token's; Basic's 6 px above and below would push the text down.
    verticalPadding: 0
    leftPadding: Type.padding + Type.spacing
    rightPadding: Type.padding + Type.spacing
    contentItem: Label {
        text: control.text
        font.weight: control.tone === "primary" ? Type.headingWeight : Type.bodyWeight
        color: !control.enabled ? Theme.textDisabled : control.tone === "primary" ? Theme.accentForeground
             : Theme.textPrimary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: Type.radius
        color: !control.enabled ? Theme.surfaceDisabled
             : control.tone === "primary" ? (control.down ? Theme.accentPressed : Theme.accent)
             : control.tone === "warning" ? (control.down ? Qt.lighter(Theme.warningContainer, 1.4) : Theme.warningContainer)
             : (control.down ? Theme.buttonFillPressed : Theme.buttonFill)
        border.color: !control.enabled ? Theme.outlineVariant : control.tone === "primary" ? Theme.accent
                    : control.tone === "warning" ? Theme.warning : Theme.outline
        border.width: 1
        // The focus ring sits outside the button, on the header, so it shows
        // on the accent-filled primary as well.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: 6
            color: "transparent"
            border.width: 2
            border.color: Theme.focusRing
            visible: control.visualFocus
        }
    }
}
