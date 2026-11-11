// Text fields that read on the dark window: a dark fill, a visible border, and
// a teal focus border two pixels wide, so the field being typed in stands out.
import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.TextField {
    id: control
    color: enabled ? "#e8edf5" : "#6b7a8c"
    placeholderTextColor: "#8597ab"
    selectionColor: "#215a68"
    selectedTextColor: "#ffffff"
    background: Rectangle {
        implicitWidth: 200
        implicitHeight: 32
        radius: 4
        color: control.enabled ? "#11151c" : "#151d28"
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? "#6fd4bf" : "#647f9e"
    }
}
