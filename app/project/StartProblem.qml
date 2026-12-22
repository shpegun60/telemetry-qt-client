// The project given at start could not be opened - it is open in another
// window, or not where it was: said in a small window of its own instead of
// an empty main window. Closing it ends the program (main.cpp). MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

ApplicationWindow {
    id: window
    objectName: "startProblemWindow"
    required property string message
    title: qsTr("Telemetry Client")
    visible: true
    flags: Qt.Dialog
    width: Math.round(Type.bodyPixels * 34)
    height: content.implicitHeight + 2 * Type.groupSpacing
    color: Theme.surfaceWindow
    font.pointSize: Type.body

    // Its height follows the words; the words follow only the width.
    ColumnLayout {
        id: content
        x: Type.groupSpacing
        y: Type.groupSpacing
        width: window.width - 2 * Type.groupSpacing
        spacing: Type.groupSpacing
        Label {
            objectName: "startProblemText"
            Layout.fillWidth: true
            text: window.message
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.textPrimary
        }
        Button {
            id: ok
            objectName: "startProblemOk"
            Layout.alignment: Qt.AlignRight
            text: qsTr("OK")
            highlighted: true
            focus: true
            onClicked: window.close()
            Keys.onReturnPressed: window.close()
            Keys.onEnterPressed: window.close()
        }
    }
    Shortcut {
        sequence: "Escape"
        onActivated: window.close()
    }
    Component.onCompleted: ok.forceActiveFocus()
}
