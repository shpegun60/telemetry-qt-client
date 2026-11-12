// A compact combo box: the Basic one, a control high, one ▾ chevron as the
// connection selector has, its list rows a row high.
import QtQuick
import QtQuick.Controls.Basic as Basic
import Telemetry.UX

Basic.ComboBox {
    id: control
    implicitHeight: Type.controlHeight
    leftPadding: Type.padding
    rightPadding: Type.padding + (indicator ? indicator.width + Type.spacing : 0)
    indicator: Text {
        x: control.width - width - Type.padding
        y: Math.round((control.height - height) / 2)
        text: "▾"
        font.pixelSize: Math.round(Type.bodyPixels * 0.9)
        color: control.enabled ? Theme.textSecondary : Theme.textDisabled
    }
    delegate: Basic.ItemDelegate {
        required property var model
        required property int index
        width: ListView.view.width
        implicitHeight: Type.rowHeight
        verticalPadding: Type.tight
        horizontalPadding: Type.padding
        text: !control.textRole ? model.modelData
            : Array.isArray(control.model) ? model.modelData[control.textRole] : model[control.textRole]
        font.weight: control.currentIndex === index ? Font.DemiBold : Font.Normal
        highlighted: control.highlightedIndex === index
        hoverEnabled: control.hoverEnabled
    }
}
