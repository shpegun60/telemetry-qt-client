// What is wrong, what stays as it is, and the buttons that help: one entry of Words.js. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

RowLayout {
    id: block
    // { title, text, bad, actions: [{ act, text }] }, or null for nothing.
    property var said: null
    // Its first button is the accent of the page.
    property bool accented: false
    // Quiet: no mark, and the words in the ordinary colours.
    property bool plain: false
    signal chosen(string act)
    // The models tell of any change at once: only other words make the buttons anew, and are heard.
    readonly property string key: said && (said.title || said.text) ? JSON.stringify(said) : ""
    readonly property var shown: key.length > 0 ? JSON.parse(key) : { title: "", text: "", actions: [] }
    visible: key.length > 0
    spacing: Type.groupSpacing
    onShownChanged: if (visible && !plain) Accessible.announce([shown.title, shown.text].filter(words => !!words).join(". "))

    ErrorGlyph {
        visible: !block.plain
        color: block.shown.bad ? Theme.error : Theme.warning
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 4
    }
    ColumnLayout {
        spacing: Type.spacing
        Label {
            objectName: block.objectName + "_title"
            visible: text.length > 0
            text: block.shown.title || ""
            textFormat: Text.PlainText
            color: block.plain ? Theme.textPrimary : block.shown.bad ? Theme.error : Theme.warning
            font.weight: Type.headingWeight
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Accessible.role: Accessible.AlertMessage
        }
        Label {
            objectName: block.objectName + "_text"
            visible: text.length > 0
            text: block.shown.text || ""
            textFormat: Text.PlainText
            color: block.plain ? Theme.textSecondary : block.shown.title ? Theme.textPrimary : Theme.warning
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Flow {
            visible: actions.count > 0
            spacing: Type.padding
            Layout.fillWidth: true
            Layout.topMargin: Type.tight
            Repeater {
                id: actions
                model: block.shown.actions || []
                Button {
                    required property var modelData
                    required property int index
                    objectName: block.objectName + "_" + modelData.act
                    text: modelData.text
                    highlighted: block.accented && index === 0
                    onClicked: block.chosen(modelData.act)
                }
            }
        }
    }
}
