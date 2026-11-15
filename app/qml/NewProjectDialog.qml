// New project: a name, a location and the file they lead to. ProjectState says
// what stands in the way; the window creates the project. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls

Dialog {
    id: dialog
    objectName: "newProjectDialog"
    required property QtObject project
    // Local paths and their URLs (fileTransfers): Browse… speaks URLs.
    required property QtObject paths
    signal createRequested(string file)
    signal openRequested(string path)
    // A name typed, or Create pressed: only then is an empty name a problem.
    property bool touched: false
    // Bumped to ask again: the folders may have changed since the last answer.
    property int revision: 0
    readonly property var planned: {
        const asked = dialog.revision
        return dialog.project.plan(nameField.text, locationField.text, folderBox.checked)
    }
    readonly property string problem: planned.problem || ""
    readonly property string file: planned.file || ""
    readonly property string openable: planned.openable || ""
    readonly property bool canCreate: problem.length === 0 && file.length > 0
    readonly property bool problemShown: problem.length > 0 && (touched || nameField.text.length > 0)
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(320, Math.min(560, (parent ? parent.width : 560) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("New project")
    closePolicy: Popup.CloseOnEscape

    // Opens at location, a folder; the name starts empty.
    function show(location) {
        nameField.text = ""
        locationField.text = nativePath(location)
        folderBox.checked = true
        touched = false
        ++revision
        open()
    }
    function create() {
        touched = true
        ++revision
        if (canCreate)
            dialog.createRequested(file)
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).replace(/\//g, "\\") : String(path)
    }
    onOpened: nameField.forceActiveFocus(Qt.TabFocusReason)

    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label { text: qsTr("Name"); color: Theme.textSecondary }
        TextField {
            id: nameField
            objectName: "newProjectName"
            Layout.fillWidth: true
            maximumLength: 120
            selectByMouse: true
            Accessible.name: qsTr("Project name")
            onTextEdited: dialog.touched = true
            onAccepted: dialog.create()
        }
        Label {
            Layout.topMargin: Type.spacing
            text: qsTr("Location")
            color: Theme.textSecondary
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Type.spacing
            TextField {
                id: locationField
                objectName: "newProjectLocation"
                Layout.fillWidth: true
                selectByMouse: true
                Accessible.name: qsTr("Location")
                onAccepted: dialog.create()
            }
            Button {
                objectName: "newProjectBrowse"
                text: qsTr("Browse…")
                onClicked: {
                    locationDialog.currentFolder = dialog.paths.urlOfLocalFile(locationField.text)
                    locationDialog.open()
                }
            }
        }
        CheckBox {
            id: folderBox
            objectName: "newProjectFolder"
            text: qsTr("Create a folder for the project")
            checked: true
        }
        Label {
            objectName: "newProjectPreview"
            Layout.fillWidth: true
            Layout.topMargin: Type.spacing
            visible: dialog.canCreate
            text: qsTr("Creates %1").arg(dialog.file)
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            color: Theme.textSecondary
        }
        Label {
            objectName: "newProjectProblem"
            Layout.fillWidth: true
            Layout.topMargin: Type.spacing
            visible: dialog.problemShown
            text: dialog.problem
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.error
        }
        LinkButton {
            objectName: "newProjectOpenExisting"
            visible: dialog.problemShown && dialog.openable.length > 0
            text: qsTr("Open it")
            tint: Theme.accent
            onClicked: {
                const path = dialog.openable
                dialog.close()
                dialog.openRequested(path)
            }
        }
    }
    footer: Item {
        implicitWidth: buttons.implicitWidth + 2 * Type.padding
        implicitHeight: Type.controlHeight + 2 * Type.padding
        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Type.padding
            spacing: Type.spacing
            Button {
                objectName: "newProjectCreate"
                text: qsTr("Create")
                enabled: dialog.canCreate
                highlighted: true
                onClicked: dialog.create()
            }
            Button {
                objectName: "newProjectCancel"
                text: qsTr("Cancel")
                onClicked: dialog.reject()
            }
        }
    }
    FolderDialog {
        id: locationDialog
        objectName: "newProjectLocationDialog"
        title: qsTr("Choose a location")
        onAccepted: locationField.text = dialog.nativePath(dialog.paths.localFileOf(selectedFolder))
    }
}
