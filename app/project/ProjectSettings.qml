// Project settings: the name, which is the project file's, and where that file
// is. The host checks the name and renames the file. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "projectSettingsDialog"
    required property QtObject project
    property QtObject presentation: null
    signal nameAccepted(string name)
    property bool attempted: false
    property string openedRoot: ""
    property string forgetProblem: ""
    readonly property int unavailableCount: presentation ? presentation.unavailableCount : 0
    readonly property string typedName: nameField.text.trim()
    // The host's words: a name a file can carry, not taken in the folder.
    readonly property string nameProblem: visible && typedName !== project.name ? project.renameProblem(typedName) : ""
    readonly property bool canSave: project.active && nameProblem.length === 0 && typedName !== project.name
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("Project settings")
    closePolicy: Popup.CloseOnEscape

    function nativePath(path) {
        return Qt.platform.os === "windows" ? String(path).replace(/\//g, "\\") : String(path)
    }
    function saveName() {
        if (!canSave)
            return
        attempted = true
        dialog.nameAccepted(typedName)
    }
    onAboutToShow: {
        attempted = false
        forgetProblem = ""
        openedRoot = project.rootPath
        nameField.text = project.name
    }
    onOpened: {
        nameField.forceActiveFocus(Qt.TabFocusReason)
        nameField.selectAll()
    }
    Connections {
        target: dialog.project
        function onStateChanged() {
            if (dialog.visible && (!dialog.project.active || dialog.project.rootPath !== dialog.openedRoot))
                dialog.close()
        }
    }
    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label { text: qsTr("Project name"); color: Theme.textSecondary }
        TextField {
            id: nameField
            objectName: "projectSettingsName"
            Layout.fillWidth: true
            maximumLength: 120
            selectByMouse: true
            Accessible.name: qsTr("Project name")
            onAccepted: dialog.saveName()
            onTextEdited: dialog.attempted = false
        }
        Label {
            objectName: "projectSettingsProblem"
            Layout.fillWidth: true
            visible: text.length > 0
            color: Theme.error
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: dialog.nameProblem.length > 0 ? dialog.nameProblem
                : dialog.attempted ? dialog.project.error : ""
        }
        Label {
            objectName: "projectSettingsRenames"
            Layout.fillWidth: true
            visible: dialog.canSave
            text: qsTr("Renames the file to %1.tproj. Its folder keeps its name.").arg(dialog.typedName)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.textSecondary
        }
        Label {
            Layout.topMargin: Type.spacing
            text: qsTr("Project file")
            color: Theme.textSecondary
        }
        TextField {
            objectName: "projectSettingsFile"
            Layout.fillWidth: true
            readOnly: true
            text: dialog.nativePath(dialog.project.file)
            selectByMouse: true
            Accessible.name: qsTr("Project file, read only")
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: Type.spacing
            visible: dialog.unavailableCount > 0
            spacing: Type.spacing
            Label {
                text: qsTr("Saved entries (%1 unavailable)").arg(dialog.unavailableCount)
                font.weight: Type.headingWeight
                color: Theme.textPrimary
            }
            ListView {
                id: unavailable
                objectName: "projectSettingsUnavailable"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(4 * Type.rowHeight, contentHeight)
                model: dialog.presentation ? dialog.presentation.unresolved : []
                clip: true
                delegate: Label {
                    required property string modelData
                    width: unavailable.width
                    text: modelData
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                    wrapMode: Text.Wrap
                    topPadding: Type.tight
                    bottomPadding: Type.tight
                }
                ScrollBar.vertical: ScrollBar {}
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Forget the documents confirmed missing. Files on disk are kept; a Watchlist path a device lacks stays a row of the Watchlist, removed there.")
                color: Theme.textSecondary
                wrapMode: Text.Wrap
            }
            Button {
                objectName: "projectSettingsForgetUnavailable"
                text: qsTr("Forget unavailable entries")
                onClicked: dialog.forgetProblem = dialog.presentation && dialog.presentation.forgetUnresolved()
                    ? "" : qsTr("These entries could not be forgotten now.")
            }
            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: dialog.forgetProblem
                color: Theme.error
                wrapMode: Text.Wrap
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
                objectName: "projectSettingsSave"
                text: qsTr("Save")
                enabled: dialog.canSave
                highlighted: true
                onClicked: dialog.saveName()
            }
            Button {
                objectName: "projectSettingsCancel"
                text: qsTr("Cancel")
                onClicked: dialog.close()
            }
        }
    }
}
