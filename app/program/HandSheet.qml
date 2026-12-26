// What a link of the window opens: the same by hand, giving a program to others, and a value of the
// device in a Qt program that is there already. Steps to follow with whole paths; nothing is run. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "ByHand.js" as ByHand
import "Words.js" as Words

Dialog {
    id: sheet
    required property var host
    // "byHand", "give" or "into"; the program of give, its folder and its target.
    property string kind: "byHand"
    property string folder: ""
    property string target: ""
    // Of into: Qt Widgets in the place of Qt Quick.
    property bool widgets: false
    readonly property QtObject source: host.source
    readonly property string programName: (host.created ? host.maker.facts.name : host.maker.name) || "MyDevice" // untranslated: the name of a program
    // What the steps are made of (ByHand.js).
    readonly property var now: {
        const needs = host.needs, maker = host.maker, first = maker.fields.count > 0 ? maker.fields.get(0) : null
        // After Create it is about the program that was made, whatever is connected by now.
        const made = host.created, words = (made ? maker.facts.command : maker.command) || []
        return { windows: Qt.platform.os === "windows", folder: kind === "give" ? folder : maker.folder, name: programName,
                 target: kind === "give" ? target : programName.toLowerCase(), link: (made && kind !== "give" ? host.made.link : source.link) || {},
                 fromDevice: made ? host.made.fromDevice : source.state === "device", python: needs.python.length > 0,
                 field: first && first.path ? first.path : "motor/Speed", command: words.length > 0 ? maker.commandLine(["python"].concat(words)) : "",
                 qt: needs.qtFolder, compiler: needs.compilerFolder, cmake: needs.cmakeFolder, ninja: needs.ninjaFolder,
                 sdk: needs.sdkFolder, ux: needs.uxFolder, sdkVersion: needs.sdkVersion, uxVersion: needs.uxVersion, codegen: needs.codegenFolder }
    }
    // Made anew only when they are other ones: a button keeps the keys.
    readonly property string stepsKey: JSON.stringify(!opened ? [] : kind === "give" ? ByHand.giving(now) : kind !== "into" ? ByHand.making(now)
                                                      : widgets ? ByHand.intoWidgets(now) : ByHand.intoQuick(now))
    readonly property var steps: JSON.parse(stepsKey)
    objectName: "handSheet"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.max(320, Math.min(Type.bodyPixels * 60, parent.width - 2 * Type.groupSpacing))
    height: Math.min(implicitHeight, parent.height - 2 * Type.groupSpacing)
    modal: true
    padding: Type.columnGap
    closePolicy: Popup.CloseOnEscape
    title: {
        switch (kind) {
        case "give": return qsTr("Give it to others")
        case "into": return qsTr("Into a Qt program you have already")
        }
        return qsTr("The same by hand")
    }
    onOpened: {
        page.contentY = 0
        closing.forceActiveFocus(Qt.TabFocusReason)
    }

    function show(kind, folder, name, target) {
        sheet.kind = kind
        sheet.folder = folder || ""
        sheet.target = (target || name || "").toLowerCase()
        open()
    }
    component Rare: LinkButton { Layout.leftMargin: -Type.tight; Layout.alignment: Qt.AlignTop }
    component About: Label {
        color: Theme.textSecondary
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        // On the line of the link before it.
        Layout.topMargin: Math.round((Type.rowHeight - Type.bodyPixels * 1.33) / 2)
    }

    header: RowLayout {
        Label {
            text: sheet.title
            font.weight: Type.headingWeight
            font.pointSize: Type.heading
            elide: Text.ElideRight
            Layout.fillWidth: true
            Layout.margins: Type.columnGap
            Layout.bottomMargin: 0
        }
        LinkButton {
            objectName: "sheetPage"
            text: qsTr("The whole page…")
            Layout.margins: Type.columnGap
            Layout.bottomMargin: 0
            onClicked: sheet.host.openPage(sheet.kind === "give" ? "give" : sheet.kind === "into" ? (sheet.widgets ? "widgets" : "into") : "whole")
        }
    }
    contentItem: Flickable {
        id: page
        implicitHeight: all.implicitHeight
        contentHeight: all.implicitHeight
        clip: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { id: bar }
        ColumnLayout {
            id: all
            width: page.width - (page.contentHeight > page.height ? bar.width : 0)
            spacing: Type.columnGap
            RowLayout {
                visible: sheet.kind === "into"
                spacing: Type.tight
                Repeater {
                    model: [qsTr("Qt Quick"), qsTr("Qt Widgets")]
                    Button {
                        required property string modelData
                        required property int index
                        objectName: "sheetWay" + index
                        text: modelData
                        checkable: true
                        flat: !checked
                        Binding on checked { value: sheet.widgets === (index === 1) }
                        onClicked: sheet.widgets = index === 1
                    }
                }
            }
            Repeater {
                model: sheet.steps
                RowLayout {
                    id: step
                    required property var modelData
                    required property int index
                    objectName: "sheetStep" + index
                    spacing: Type.groupSpacing
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("%1.").arg(step.index + 1)
                        color: Theme.textSecondary
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: Type.bodyPixels
                    }
                    ColumnLayout {
                        spacing: Type.spacing
                        RowLayout {
                            spacing: Type.groupSpacing
                            Label { text: step.modelData.words; textFormat: Text.PlainText; wrapMode: Text.Wrap; Layout.fillWidth: true }
                            Button {
                                objectName: "sheetDisconnect"
                                visible: !!step.modelData.letGo && sheet.source.linked
                                text: qsTr("Disconnect")
                                onClicked: {
                                    closing.forceActiveFocus(Qt.TabFocusReason)
                                    sheet.host.letGo()
                                }
                            }
                        }
                        CodeLines { visible: lines.length > 0; lines: step.modelData.lines }
                    }
                }
            }
            Label {
                visible: sheet.kind === "give"
                text: qsTr("Before you give it to a customer, read the page about the licence: a part of Qt in it is under the GPL, unless you buy Qt.")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Rectangle { visible: sheet.kind === "byHand"; Layout.fillWidth: true; implicitHeight: 1; color: Theme.outlineVariant }
            Label { visible: sheet.kind === "byHand"; text: qsTr("Only if you want …"); font.weight: Type.headingWeight }
            GridLayout {
                visible: sheet.kind === "byHand"
                columns: 2
                columnSpacing: Type.sectionSpacing
                rowSpacing: Type.spacing
                Layout.fillWidth: true
                Rare { text: qsTr("to see it in Your programs"); onClicked: { sheet.close(); sheet.host.act("add-other") } }
                About { text: qsTr("Add a program…, and its folder.") }
                Rare { text: qsTr("to use a Qt program you have already"); onClicked: sheet.kind = "into" }
                About { text: qsTr("Quick or Widgets: a few lines in it.") }
                Rare { text: qsTr("only one firmware"); onClicked: sheet.host.openPage("only") }
                About { text: qsTr("Copy descriptor.bin into %1, and a new one after each new firmware. Then build.").arg(Words.nativePath(sheet.programName + "/device")) }
                Rare { text: qsTr("to give it to others"); onClicked: sheet.show("give", sheet.host.maker.target, sheet.programName) }
                About { text: qsTr("One folder of about 140 MB, for a computer without Qt.") }
                Rare { text: qsTr("C++ without Qt"); onClicked: sheet.host.openAddress(Words.sdkPages + "codegen/CreateClientCode.md") } // untranslated: an address
                About { text: qsTr("CreateClientCode.bat makes the code from the same file.") }
                Rare { text: qsTr("the libraries inside your git"); onClicked: sheet.host.openPage("git") }
                ColumnLayout {
                    spacing: Type.spacing
                    About { text: qsTr("Type these in %1, after git init. The page has the lines for CMakeLists.txt.").arg(sheet.programName) }
                    CodeLines { lines: ByHand.submodules(sheet.now) }
                }
            }
        }
    }
    footer: Item {
        implicitHeight: closing.implicitHeight + Type.columnGap
        Button {
            id: closing
            objectName: "sheetClose"
            anchors { right: parent.right; bottom: parent.bottom; margins: Type.columnGap }
            text: qsTr("Close")
            onClicked: sheet.close()
        }
    }
}
