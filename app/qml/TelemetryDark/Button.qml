// Telemetry's button: the Basic button, except a checked one - a segment of a
// mode switch, a toggle - which is filled with the selection colour and
// labelled in the selected foreground (4.71:1), so the chosen segment reads
// as chosen, never as disabled; and a disabled one, filled and labelled in
// the disabled colours, so it never looks as if it could be pressed.
// Highlighted buttons keep Basic's look.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Telemetry.UX

T.Button {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: 6
    horizontalPadding: padding + 2
    spacing: 6

    readonly property color labelColor: !control.enabled ? Theme.textDisabled
        : control.checked ? Theme.selectedForeground
        : control.highlighted ? control.palette.brightText
        : control.flat && !control.down ? (control.visualFocus ? control.palette.highlight : control.palette.windowText)
        : control.palette.buttonText

    icon.width: 24
    icon.height: 24
    icon.color: labelColor

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display

        icon: control.icon
        text: control.text
        font: control.font
        color: control.labelColor
    }

    background: Rectangle {
        implicitWidth: 100
        implicitHeight: 40
        visible: !control.flat || control.down || control.checked || control.highlighted
        color: !control.enabled ? Theme.surfaceDisabled
             : Color.blend(control.checked ? Theme.selectionFill
                                           : control.highlighted ? control.palette.dark : control.palette.button,
                           control.palette.mid, control.down ? 0.5 : 0.0)
        border.color: control.visualFocus ? control.palette.highlight : control.palette.windowText
        border.width: control.visualFocus ? 2 : 0
    }
}
