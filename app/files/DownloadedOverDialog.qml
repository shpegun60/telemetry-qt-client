// A file of the device was downloaded over one that is open in the Viewer with
// edits not saved, made before it or while it was read. The tab has the file
// from before with the edits, the disk the download, and a Save asks before it
// puts the one in the place of the other. Here it is asked which is wanted: Keep
// the edits, which has the keyboard, or Show the downloaded file. One at a time. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

Dialog {
    id: dialog
    objectName: "downloadedOverDialog"
    // The FileContent of a local file that is open, null without a tab.
    property var contentOf: function(localFile) { return null }
    // Whether that tab still has the file from before the download.
    property var before: function(localFile) { return false }

    property string file: ""
    readonly property var content: visible ? contentOf(file) : null
    // Edited since it was asked: in a Viewer of its own window.
    property bool editedOn: false
    Connections {
        target: dialog.content
        function onBytesEdited() { dialog.editedOn = true }
    }
    property var waiting: []
    // Saved in a Viewer of its own window, or the tab closed: nothing is left to
    // choose between. Edits only taken back there can be brought back.
    readonly property bool stands: !visible || before(file)
    onStandsChanged: if (!stands) Qt.callLater(leave)
    function leave() { if (visible && !before(file)) close() }
    readonly property bool takenBack: !!content && !content.modified
    readonly property string fileName: file.substring(Math.max(file.lastIndexOf("/"), file.lastIndexOf("\\")) + 1)

    function ask(localFile) {
        if (!waiting.includes(localFile))
            waiting = waiting.concat([localFile])
        next()
    }
    function next() {
        while (!visible && waiting.length > 0) {
            file = waiting[0]
            waiting = waiting.slice(1)
            editedOn = false
            // Saved while it waited: nothing to choose between.
            if (before(file)) {
                settling.restart()
                open()
            }
        }
    }
    // It comes by itself, over whatever is done just then: a press that was on
    // its way is not its answer.
    Timer {
        id: settling
        interval: Application.styleHints.mouseDoubleClickInterval
    }
    onClosed: Qt.callLater(next)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(280, Math.min(520, (parent ? parent.width : 520) - 2 * Type.groupSpacing))
    modal: true
    title: qsTr("%1 was downloaded over your edits").arg(fileName)
    ColumnLayout {
        width: parent.width
        spacing: Type.spacing
        Label {
            objectName: "downloadedOverText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: dialog.takenBack
                  ? qsTr("The device's file is on the disk. The Viewer still has the one from before. You took your edits to it back; Redo brings them again.")
                  : qsTr("The device's file is on the disk. The Viewer still has the one from before, with your edits, which are not saved. Save asks before it puts it in the place of the download.")
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: qsTr("To have both, keep the edits and choose Save a copy as… in the tab's menu.")
        }
    }
    footer: DialogButtonBox {
        Button {
            id: keep
            objectName: "downloadedOverKeep"
            text: qsTr("Keep the edits")
            // The safe way on carries the accent, not the accepting role.
            primary: true
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: if (!settling.running) dialog.reject()
        }
        Button {
            objectName: "downloadedOverShow"
            text: qsTr("Show the downloaded file")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (settling.running) return
                dialog.close()
                const content = dialog.contentOf(dialog.file)
                if (!content) return
                // Edited further in a Viewer of its own window: asked again.
                if (content.modified && dialog.editedOn) dialog.ask(dialog.file)
                // The file as it is on the disk, the edits dropped.
                else content.reload()
            }
        }
    }
    onOpened: keep.forceActiveFocus(Qt.TabFocusReason)
}
