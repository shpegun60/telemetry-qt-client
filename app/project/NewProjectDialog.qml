// New project and Save project as: a name, a location and the file they lead
// to. ProjectState says what stands in the way; the window creates the project,
// or ProjectCopy copies it. MIT.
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
    // Where the name and the location lead, and what stands in the way (ProjectPlan).
    // The disk answers later, so a word typed is never held up by a slow one.
    required property QtObject planner
    // Local paths and their URLs (fileTransfers): Browse… speaks URLs.
    required property QtObject paths
    // Save as: the copy's sizes and the drive's free space (ProjectCopy).
    property QtObject copier: null
    // "new", or "saveAs": the folder is always new, recordings may stay out.
    property string mode: "new"
    readonly property bool saving: mode === "saveAs"
    signal createRequested(string file)
    signal copyRequested(string file, bool leaveRecordingsOut)
    signal openRequested(string path)
    // Whoever meant a program of their own took the wrong door.
    signal ownProgramRequested()
    // A name typed, or Create pressed: only then is an empty name a problem.
    property bool touched: false
    // Create was pressed, or Enter, before the disk had answered for these words: it goes on
    // once it has.
    property bool creating: false
    readonly property var planned: planner.answer
    // The disk's answer takes longer than a moment, as a share that is out of reach does.
    readonly property bool slow: planner.waiting && patience.over
    readonly property var asked: [nameField.text, locationField.text, saving || folderBox.checked, saving]
    onAskedChanged: {
        creating = false
        patience.begin(planner.restMs)
        planner.ask(nameField.text, locationField.text, saving || folderBox.checked, saving)
    }
    // Save as: what the copy takes, -1 until measured, and the drive's room.
    readonly property real needed: !saving || !copier || copier.projectBytes < 0 ? -1
        : copier.projectBytes - (recordingsBox.checked ? Math.max(0, copier.recordingBytes) : 0)
    readonly property var room: ({ free: planned.free === undefined ? -1 : planned.free, volume: planned.volume || "" })
    readonly property string spaceProblem: saving && needed >= 0 && room.free >= 0 && room.free < needed
        ? qsTr("%1 has %2 free; the copy needs %3. Leave recordings out, or choose another drive.")
              .arg(room.volume).arg(copier.sizeText(room.free)).arg(copier.sizeText(needed))
        : ""
    readonly property string problem: planned.problem || spaceProblem
    readonly property string file: planned.file || ""
    readonly property string openable: planned.openable || ""
    readonly property bool canCreate: problem.length === 0 && file.length > 0 && (!saving || needed >= 0)
    readonly property bool problemShown: problem.length > 0 && (touched || nameField.text.length > 0)
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(320, Math.min(560, (parent ? parent.width : 560) - 2 * Type.groupSpacing))
    modal: true
    title: saving ? qsTr("Save project as") : qsTr("New project")
    closePolicy: Popup.CloseOnEscape

    // New: opens at location, a folder; the name starts empty.
    function show(location) {
        mode = "new"
        nameField.text = ""
        locationField.text = nativePath(location)
        folderBox.checked = true
        touched = false
        askAgain()
        open()
    }
    // Save as: the copy's name proposed, its folder always new, the project
    // measured meanwhile.
    function showSaveAs(location, name) {
        mode = "saveAs"
        nameField.text = name
        locationField.text = nativePath(location)
        recordingsBox.checked = false
        touched = true
        askAgain()
        if (copier)
            copier.measure()
        open()
    }
    // The folders may have changed since the last answer.
    function askAgain() {
        patience.begin(0)
        planner.askNow()
    }
    function create() {
        touched = true
        creating = true
        askAgain()
        goOn()
    }
    function goOn() {
        if (!creating || planner.waiting)
            return
        creating = false
        if (!canCreate)
            return
        if (saving)
            dialog.copyRequested(file, recordingsBox.checked)
        else
            dialog.createRequested(file)
    }
    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).replace(/\//g, "\\") : String(path)
    }
    onOpened: {
        nameField.forceActiveFocus(Qt.TabFocusReason)
        nameField.selectAll()
    }
    onClosed: creating = false
    Connections {
        target: dialog.planner
        function onChanged() { dialog.goOn() }
    }
    Timer {
        id: patience
        property bool over: false
        // A moment after the disk is asked, which is once the typing has rested.
        function begin(rest) {
            over = false
            interval = rest + 400
            restart()
        }
        onTriggered: over = true
    }

    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label {
            visible: !dialog.saving
            text: qsTr("For recordings, files and the Watchlist.")
            color: Theme.textSecondary
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        LinkButton {
            objectName: "newProjectOwnProgram"
            visible: !dialog.saving
            text: qsTr("A Qt program of your own instead…")
            tint: Theme.textSecondary
            Layout.leftMargin: -Type.tight
            Layout.bottomMargin: Type.spacing
            onClicked: {
                dialog.reject()
                dialog.ownProgramRequested()
            }
        }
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
            visible: !dialog.saving
            text: qsTr("Create a folder for the project")
            checked: true
        }
        CheckBox {
            id: recordingsBox
            objectName: "saveAsLeaveRecordings"
            visible: dialog.saving
            text: dialog.copier && dialog.copier.recordingBytes >= 0
                  ? qsTr("Leave recordings out (%1)").arg(dialog.copier.sizeText(dialog.copier.recordingBytes))
                  : qsTr("Leave recordings out")
        }
        Label {
            objectName: "newProjectPreview"
            Layout.fillWidth: true
            Layout.topMargin: Type.spacing
            visible: dialog.canCreate
            text: dialog.slow ? qsTr("Checking the location…")
                  : dialog.saving
                  ? qsTr("Copies %1 to %2 and opens the copy. %3 stays as it is.")
                        .arg(dialog.copier.sizeText(Math.max(0, dialog.needed))).arg(dialog.file).arg(dialog.project.name)
                  : qsTr("Creates %1").arg(dialog.file)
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
                text: dialog.saving ? qsTr("Save") : qsTr("Create")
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
        onAccepted: {
            locationField.text = dialog.nativePath(dialog.paths.localFileOf(selectedFolder))
            dialog.askAgain()
        }
    }
}
