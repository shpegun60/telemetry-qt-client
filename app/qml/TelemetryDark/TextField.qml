// Text fields that read on the dark window: a dark fill, a visible border, and
// a teal focus border two pixels wide, so the field being typed in stands out.
import QtQuick
import Telemetry.UX
import QtQuick.Controls.Basic as Basic

Basic.TextField {
    id: control
    color: enabled ? Theme.textPrimary : Theme.textDisabled
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.stateSelected
    selectedTextColor: Theme.selectedForeground
    background: Rectangle {
        implicitWidth: 200
        implicitHeight: 32
        radius: 4
        color: control.enabled ? Theme.surfaceWindow : Theme.surfaceDisabled
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? Theme.focusRing : Theme.outline
    }
}
