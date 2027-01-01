// What a program needs on this computer: what is there and what is not, all at once. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "Words.js" as Words

Rectangle {
    id: list
    // ProgramNeeds.
    required property QtObject needs
    signal pageRequested(string key)
    signal folderRequested(string key)
    readonly property bool wide: width >= Type.bodyPixels * 48
    // The same rows once more are no change: a button keeps the keys while it is looked again.
    readonly property string key: JSON.stringify(needs.rows)
    readonly property var rows: JSON.parse(key)
    // The column of the names, as wide as the widest of them in the font that there is.
    readonly property real nameWidth: { void sample.font; return Math.max(Type.bodyPixels * 8.5, ...rows.map(row => Math.ceil(names.advanceWidth(Words.needName(row))) + 1)) }
    readonly property int firstMissing: rows.findIndex(row => row.state !== "there" && row.state !== "")
    color: Theme.surface
    border.color: Theme.outlineVariant
    radius: Type.radius
    implicitHeight: all.implicitHeight + 2 * Type.columnGap

    function act(row, act) {
        if (act === "python")
            needs.setUpPython()
        else if (act === "folder")
            list.folderRequested(row.key)
        else
            list.pageRequested(row.key)
    }

    Label { id: sample; visible: false; font.weight: Type.headingWeight }
    FontMetrics { id: names; font: sample.font }
    ColumnLayout {
        id: all
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Type.columnGap }
        spacing: Type.columnGap
        Label {
            objectName: "needsTitle"
            text: list.needs.missingCount === 1 ? qsTr("This computer needs 1 more thing") : qsTr("This computer needs %L1 more things").arg(list.needs.missingCount)
            color: Theme.warning
            font.weight: Type.headingWeight
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Accessible.role: Accessible.AlertMessage
        }
        Repeater {
            model: list.rows
            RowLayout {
                id: row
                required property var modelData
                required property int index
                readonly property bool there: modelData.state === "there"
                readonly property var said: Words.need(modelData) || { text: "", actions: [] }
                objectName: "need_" + modelData.key
                spacing: Type.groupSpacing
                Layout.fillWidth: true
                Label {
                    visible: row.there
                    text: "✓"
                    color: Theme.success
                    font.weight: Font.Bold
                    Layout.preferredWidth: Type.iconSize - 2
                    Layout.alignment: Qt.AlignTop
                    Accessible.name: qsTr("there")
                }
                ErrorGlyph {
                    visible: !row.there
                    color: Theme.warning
                    Layout.rightMargin: Type.iconSize - 2 - width
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 3
                }
                Label {
                    text: Words.needName(row.modelData)
                    font.weight: Type.headingWeight
                    Layout.preferredWidth: list.nameWidth
                    Layout.alignment: Qt.AlignTop
                }
                GridLayout {
                    columns: list.wide ? 2 : 1
                    columnSpacing: Type.sectionSpacing
                    rowSpacing: Type.padding
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Label {
                        objectName: "needText_" + row.modelData.key
                        text: row.said.text
                        textFormat: Text.PlainText
                        color: row.there ? Theme.textSecondary : Theme.textPrimary
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                    }
                    Row {
                        visible: row.said.actions.length > 0
                        spacing: Type.padding
                        Layout.alignment: Qt.AlignTop
                        Repeater {
                            model: row.said.actions
                            Button {
                                required property var modelData
                                required property int index
                                objectName: "need_" + row.modelData.key + "_" + modelData.act
                                text: modelData.text
                                enabled: modelData.act !== "python" || !list.needs.settingUp
                                highlighted: row.index === list.firstMissing && index === 0
                                Accessible.description: Words.needName(row.modelData)
                                onClicked: list.act(row.modelData, modelData.act)
                            }
                        }
                    }
                }
            }
        }
        RowLayout {
            spacing: Type.groupSpacing
            Button {
                objectName: "lookAgain"
                text: qsTr("Look again")
                onClicked: list.needs.lookAgain()
            }
            Label {
                objectName: "needsNote"
                text: list.needs.settingUp ? qsTr("Python is being set up in a window of its own. This list looks again when it is done.")
                    : list.needs.looking && list.needs.slow ? qsTr("Looking; a drive does not answer yet…")
                    : qsTr("Nothing is created yet. What you choose below stays.")
                color: Theme.textSecondary
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
    }
}
