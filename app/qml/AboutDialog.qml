// About the program. MIT.
import QtQuick
import QtQuick.Controls

Dialog {
    title: "About Telemetry Client"
    modal: true
    standardButtons: Dialog.Close
    Label {
        width: 420
        wrapMode: Text.Wrap
        text: "A ready program over the Telemetry SDK and Telemetry UX libraries. " +
              "Docking by KDDockWidgets (KDAB, GPL-2.0/3.0 or commercial)."
    }
}
