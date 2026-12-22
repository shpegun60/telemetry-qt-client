// About the program. MIT.
import QtQuick
import QtQuick.Controls
import Telemetry.UX

Dialog {
    id: about
    title: qsTr("About Telemetry Client")
    modal: true
    // Sizes of its own, from the type scale: Basic's single-button box sizes
    // its button from the box and the box from the dialog, which fed back.
    readonly property int textWidth: Math.round(Type.bodyPixels * 32)
    width: textWidth + leftPadding + rightPadding
    Column {
        spacing: Type.spacing
        Label {
            objectName: "aboutVersion"
            width: about.textWidth
            text: qsTr("Version %1").arg(Qt.application.version)
        }
        Label {
            width: about.textWidth
            wrapMode: Text.Wrap
            text: qsTr("A ready program over the Telemetry SDK and Telemetry UX libraries. Docking by KDDockWidgets (KDAB, GPL-2.0/3.0 or commercial).")
        }
    }
    footer: DialogButtonBox {
        alignment: Qt.AlignRight
        Button {
            text: qsTr("Close")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
