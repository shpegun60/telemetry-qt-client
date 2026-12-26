// The program is there: what to do with it, and which files are whose. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "Words.js" as Words

ColumnLayout {
    id: done
    required property var host
    readonly property var facts: host.maker.facts
    // Where the device was when it was made: it goes with the connection.
    property string place: ""
    property bool training: false
    // For the emulated device, which is a part of this client.
    property bool inside: false
    readonly property string name: facts.name || ""
    readonly property int files: (facts.files || []).length
    spacing: Type.sectionSpacing

    component Step: RowLayout {
        id: step
        property int number
        property string words
        default property alias more: extra.data
        spacing: Type.groupSpacing
        Layout.fillWidth: true
        Label {
            text: qsTr("%1.").arg(step.number)
            color: Theme.textSecondary
            Layout.alignment: Qt.AlignTop
            // On the line of its words, which stand in the middle of their button.
            Layout.topMargin: Math.max(0, Math.round((extra.implicitHeight - implicitHeight) / 2))
            Layout.preferredWidth: Type.bodyPixels
        }
        Label {
            objectName: "createdStep" + step.number
            text: step.words
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        RowLayout { id: extra }
    }

    ColumnLayout {
        spacing: Type.spacing
        RowLayout {
            spacing: Type.groupSpacing
            Label { text: "✓"; color: Theme.success; font.pointSize: Type.heading; font.weight: Font.Bold; Accessible.ignored: true }
            Label {
                objectName: "createdTitle"
                text: qsTr("%1 is created").arg(done.name)
                textFormat: Text.PlainText
                color: Theme.success
                font.pointSize: Type.heading
                font.weight: Type.headingWeight
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            LinkButton {
                objectName: "createdGive"
                text: qsTr("Give it to others…")
                onClicked: done.host.showSheet("give", done.facts.folder, done.name)
            }
        }
        Label {
            objectName: "createdText"
            text: qsTr("In %1: %L2 files, all yours. This window changes none of them unless you press Update.").arg(Words.nativePath(done.facts.folder || "")).arg(done.files)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            Layout.fillWidth: true
        }
    }
    ColumnLayout {
        spacing: Type.groupSpacing
        Step { number: 1; words: qsTr("Open it in Qt Creator, choose \"%1 on this computer\", and press Run.").arg(done.name) }
        Step {
            number: 2
            words: done.training ? qsTr("Start training-device.exe, in the folder of the libraries: %1.").arg(done.host.needs.librariesFolder)
                 : done.inside ? qsTr("The emulated device is a part of this client: your program does not reach it. telemetry-demo-device --port 5577, from a build of the client, is the same one by itself.")
                 : qsTr("Disconnect here: a device talks to one program at a time.")
            Label {
                objectName: "createdDisconnected"
                visible: !done.training && !done.inside && !done.host.source.linked
                text: qsTr("✓ Not connected")
                color: Theme.success
            }
            Button {
                objectName: "createdDisconnect"
                visible: !done.training && !done.inside && done.host.source.linked
                text: qsTr("Disconnect")
                onClicked: done.host.letGo()
            }
        }
        Step { number: 3; words: done.place.length > 0 ? qsTr("Press Connect in your program. %1 is filled in.").arg(done.place) : qsTr("Press Connect in your program.") }
    }
    GridLayout {
        columns: 2
        columnSpacing: Type.sectionSpacing
        rowSpacing: Type.spacing
        Layout.fillWidth: true
        // Each file and what it is, one cell after the other.
        Repeater {
            model: ["Main.qml", qsTr("the window: change it first"), // untranslated: the name of a file
                    "Device.qml", qsTr("the connection, and whether the program may write"), // untranslated: the name of a file
                    "CMakeUserPresets.json", qsTr("this computer's folders; the only file that stays out of git")] // untranslated: the name of a file
            Label {
                required property string modelData
                required property int index
                readonly property bool file: index % 2 === 0
                text: modelData
                font.family: file ? Type.fixedFamily : Qt.application.font.family
                font.pointSize: file ? Type.caption : Type.body
                color: file ? Theme.textPrimary : Theme.textSecondary
                wrapMode: Text.Wrap
                Layout.fillWidth: !file
                Layout.alignment: Qt.AlignTop
            }
        }
    }
}
