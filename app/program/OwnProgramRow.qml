// One program of the list: its line, and opened what its new firmware changed, Update under it, which
// firmware it works with, and where it leads. It writes nothing itself: OwnPrograms does, after a button. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry
import Telemetry.UX
import "Words.js" as Words

ColumnLayout {
    id: program
    required property var host
    // The list it stands in: what is open, and where the keys are.
    required property var listing
    required property int index
    // The roles of OwnPrograms this row shows. Its state is `standing` here: an Item has a state of its own.
    required property var model
    readonly property string standing: model.state
    required property string name
    required property string folder
    required property bool slow
    required property string firmware
    required property string device
    required property var changes
    required property int changeCount
    required property int common
    required property int total
    required property string description
    required property bool only
    required property bool canChange
    required property bool needsLine
    required property string cmakeTarget
    required property bool needsPresets
    required property bool busy
    required property string said
    required property var failed
    required property string undoes
    required property bool undoBlocked

    readonly property QtObject source: host.source
    readonly property bool open: listing.isOpen(folder, standing)
    readonly property bool wide: listing.width >= Type.bodyPixels * 52
    readonly property var facts: ({ name: name, folder: folder, state: standing, slow: slow, firmware: firmware, device: device, changeCount: changeCount,
                                    common: common, total: total, description: description, only: only, said: said })
    readonly property var line: Words.program(facts, source) || ({ mark: "", text: "" })
    // There is a description to put there: the device's, or the file's.
    readonly property bool updatable: (standing === "changed" || standing === "unreadable") && (source.state === "device" || source.state === "file")
    readonly property bool hasFolder: standing !== "gone" && standing !== "checking"
    readonly property bool isProgram: hasFolder && standing !== "not-a-program"
    // Said in the place of the line "Works with": what it says was just changed.
    readonly property bool justChanged: said === "works-with-any" || said === "works-with-only"
    // Change… was pressed: both answers stand there, the new one marked; nothing is written yet.
    property bool asking: false
    property bool answer: false
    readonly property alias head: heading
    spacing: 0
    onOpenChanged: if (!open) asking = false
    onSaidChanged: if (said.length > 0 && visible) Accessible.announce(qsTr("%1: %2").arg(name).arg(said === "updated" ? line.text : Words.done(facts) || line.text))

    function ask() {
        answer = !only
        asking = true
        // The keys stand on the answer that changes nothing where the other deletes a file.
        ;(only ? leave : works.second).forceActiveFocus(Qt.TabFocusReason)
    }
    function leaveIt() {
        asking = false
        change.forceActiveFocus(Qt.TabFocusReason)
    }
    function changeIt() {
        const wanted = answer
        asking = false
        heading.forceActiveFocus(Qt.TabFocusReason)
        listing.keepOpen(folder)
        host.programs.changeFirmware(index, wanted)
    }
    function updateIt() {
        listing.keepOpen(folder)
        heading.forceActiveFocus(Qt.TabFocusReason)
        host.programs.update(index)
    }
    function undoIt() {
        listing.keepOpen(folder)
        heading.forceActiveFocus(Qt.TabFocusReason)
        host.programs.undo(index)
    }
    function act(act) {
        if (act === "show")
            host.showFolder(folder)
        else if (failed.what === "undo")
            undoIt()
        else if (failed.what === "presets")
            host.programs.createPresets(index)
        else if (failed.what === "change")
            host.programs.changeFirmware(index, !only)
        else
            updateIt()
    }

    component Said: Label {
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Rectangle {
        id: heading
        objectName: "program_" + program.name
        Layout.fillWidth: true
        implicitHeight: Type.controlHeight + Type.spacing
        radius: Type.radius
        activeFocusOnTab: activeFocus || program.listing.current === program.index
        color: program.open ? Theme.stateSelectedInactive : over.hovered ? Theme.stateHover : "transparent"
        border.width: activeFocus ? 2 : 0
        border.color: Theme.focusRing
        Accessible.role: Accessible.ListItem
        Accessible.name: qsTr("%1, %2").arg(program.name).arg(program.line.text)
        Accessible.description: program.folder
        Accessible.focusable: true
        Accessible.expandable: true
        Accessible.expanded: program.open
        Accessible.onPressAction: program.listing.toggle(program.index)
        // Once the keys have come: the one they leave is a stop of Tab until then.
        onActiveFocusChanged: if (activeFocus) Qt.callLater(row => program.listing.current = row, program.index)
        Keys.onPressed: event => program.listing.press(event, program.index)
        HoverHandler { id: over }
        TapHandler {
            onTapped: {
                heading.forceActiveFocus(Qt.MouseFocusReason)
                program.listing.toggle(program.index)
            }
        }
        RowLayout {
            anchors { fill: parent; leftMargin: Type.spacing; rightMargin: Type.groupSpacing }
            spacing: Type.padding
            Chevron { open: program.open; Layout.preferredWidth: Type.iconSize; Layout.preferredHeight: Type.iconSize }
            Label {
                text: program.name
                textFormat: Text.PlainText
                font.weight: Type.headingWeight
                elide: Text.ElideRight
                Layout.preferredWidth: Type.bodyPixels * (program.wide ? 12 : 9)
            }
            Item {
                Layout.preferredWidth: Type.iconSize - 2
                Layout.preferredHeight: Type.iconSize - 2
                ErrorGlyph {
                    anchors.centerIn: parent
                    visible: program.line.mark === "warn" || program.line.mark === "bad"
                    color: program.line.mark === "bad" ? Theme.error : Theme.warning
                }
                Label { anchors.centerIn: parent; visible: program.line.mark === "good"; text: "✓"; font.weight: Font.Bold; color: Theme.success }
                Rectangle { anchors.centerIn: parent; visible: program.line.mark === ""; width: 8; height: 2; color: Theme.textMuted }
            }
            Label {
                objectName: "programLine"
                text: program.line.text
                textFormat: Text.PlainText
                color: program.line.mark === "warn" ? Theme.warning : program.line.mark === "bad" ? Theme.error
                     : program.line.mark === "good" ? Theme.success : Theme.textSecondary
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Label {
                visible: program.wide
                text: program.folder
                textFormat: Text.PlainText
                color: Theme.textMuted
                elide: Text.ElideLeft
                Layout.maximumWidth: program.listing.width * 0.34
            }
        }
    }
    ColumnLayout {
        visible: program.open
        spacing: Type.groupSpacing
        Layout.fillWidth: true
        Layout.leftMargin: Type.iconSize + Type.padding + Type.spacing
        Layout.rightMargin: Type.groupSpacing
        Layout.topMargin: Type.groupSpacing
        Layout.bottomMargin: Type.sectionSpacing

        Said { objectName: "programLead"; visible: text.length > 0; text: Words.programLead(program.facts, program.source) }
        Said {
            objectName: "programPlace"
            visible: !program.wide
            text: program.folder
            color: Theme.textMuted
            wrapMode: Text.WrapAnywhere
        }
        TelemetryChangesTable {
            objectName: "programChanges"
            visible: program.standing === "changed"
            changes: visible ? program.changes : []
            Layout.fillWidth: true
        }
        ProblemBlock {
            objectName: "programFailed"
            said: program.failed && program.failed.state ? Words.failed(program.failed, program.facts) : null
            Layout.fillWidth: true
            onChosen: act => program.act(act)
        }
        RowLayout {
            // Its own failure has Try again; another one is no reason against it.
            visible: program.updatable && (!program.failed || program.failed.what !== "update")
            spacing: Type.groupSpacing
            Layout.fillWidth: true
            Button {
                id: update
                objectName: "programUpdate"
                text: qsTr("Update")
                highlighted: true
                enabled: !program.busy
                Layout.alignment: Qt.AlignTop
                onClicked: program.updateIt()
                Accessible.description: updating.text
            }
            Said { id: updating; objectName: "programUpdating"; text: Words.updating(program.facts, program.source); color: Theme.textSecondary; Layout.topMargin: 3 }
        }
        ProblemBlock {
            objectName: "programNeedsLine"
            said: program.isProgram && program.needsLine && program.standing !== "no-telemetry"
                ? { title: qsTr("CMakeLists.txt has no line about the device yet"),
                    text: qsTr("Add telemetry_device_types(%1). Until then the file alone does nothing.").arg(program.cmakeTarget), actions: [] } : null
            Layout.fillWidth: true
        }
        ProblemBlock {
            objectName: "programPresets"
            said: program.isProgram && program.needsPresets && program.standing !== "no-telemetry" && program.failed.what !== "presets"
                ? { title: qsTr("It does not know where Qt and the libraries are here"),
                    text: qsTr("Create it writes CMakeUserPresets.json with the folders of this computer. Git leaves that file out, and no other file is touched."),
                    actions: [{ act: "presets", text: qsTr("Create it") }] } : null
            Layout.fillWidth: true
            onChosen: {
                program.listing.keepOpen(program.folder)
                program.head.forceActiveFocus(Qt.TabFocusReason)
                program.host.programs.createPresets(program.index)
            }
        }
        // As it is: a line, nothing that could be pressed by the way.
        RowLayout {
            objectName: "programWorks"
            visible: program.isProgram && program.standing !== "no-telemetry" && !program.asking && !program.justChanged
            spacing: Type.spacing
            Label { text: qsTr("Works with"); color: Theme.textSecondary }
            Label {
                objectName: "programWorksWith"
                text: !program.only ? qsTr("any firmware") : program.firmware.length > 0 ? qsTr("only firmware %1").arg(program.firmware) : qsTr("only one firmware")
                textFormat: Text.PlainText
            }
            LinkButton {
                id: change
                objectName: "programChange"
                text: qsTr("Change…")
                enabled: program.canChange && !program.busy
                onClicked: program.ask()
            }
            Label {
                visible: !program.canChange
                text: program.only ? "" : qsTr("Connect its device for only one.")
                color: Theme.textMuted
            }
        }
        // Asked for: both answers, and the button that does it.
        Rectangle {
            objectName: "programAsking"
            visible: program.asking
            Layout.fillWidth: true
            implicitHeight: asked.implicitHeight + 2 * Type.columnGap
            color: Theme.surface
            border.color: Theme.outlineVariant
            radius: Type.radius
            ColumnLayout {
                id: asked
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: Type.columnGap }
                spacing: Type.columnGap
                WorksWith {
                    id: works
                    firmware: program.source.firmware || program.firmware
                    only: program.answer
                    beside: program.wide
                    onChosen: only => program.answer = only
                    Layout.fillWidth: true
                }
                GridLayout {
                    columns: program.wide ? 2 : 1
                    columnSpacing: Type.groupSpacing
                    rowSpacing: Type.padding
                    Layout.fillWidth: true
                    Row {
                        spacing: Type.padding
                        Layout.alignment: Qt.AlignTop
                        Button {
                            objectName: "programChangeIt"
                            text: qsTr("Change it")
                            highlighted: true
                            enabled: program.answer !== program.only
                            onClicked: program.changeIt()
                            Accessible.description: changing.text
                        }
                        Button { id: leave; objectName: "programLeaveIt"; text: qsTr("Leave it"); onClicked: program.leaveIt() }
                    }
                    Said {
                        id: changing
                        objectName: "programChanging"
                        text: program.answer === program.only ? qsTr("That is how it is now.") : Words.changing(program.answer, program.facts)
                        color: Theme.textSecondary
                        Layout.topMargin: program.wide ? 3 : 0
                    }
                }
            }
        }
        // What was just done, and the way back.
        RowLayout {
            id: happened
            objectName: "programDone"
            readonly property string words: Words.done(program.facts) || ""
            visible: words.length > 0 && !program.asking
            spacing: Type.groupSpacing
            Layout.fillWidth: true
            Label { text: "✓"; color: Theme.success; font.weight: Font.Bold; Accessible.ignored: true }
            Label {
                objectName: "programDoneText"
                text: happened.words
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(implicitWidth)
            }
            LinkButton {
                objectName: "programUndoHere"
                visible: program.undoes.length > 0 && program.justChanged
                enabled: !program.undoBlocked && !program.busy
                text: qsTr("Undo")
                onClicked: program.undoIt()
            }
        }
        Said {
            objectName: "programUndoBlocked"
            visible: program.undoes.length > 0 && program.undoBlocked
            text: qsTr("Undo is not possible: somebody else has changed %1 since.").arg(program.description || Words.descriptionFile())
            color: Theme.textSecondary
        }
        Flow {
            spacing: Type.groupSpacing
            Layout.fillWidth: true
            Layout.leftMargin: -Type.tight
            LinkButton { objectName: "programFind"; visible: program.standing === "gone"; text: qsTr("Find it…"); onClicked: program.host.act("find", { row: program.index }) }
            LinkButton {
                objectName: "programInto"
                visible: program.standing === "no-telemetry"
                text: qsTr("Into a Qt program you have already…")
                onClicked: program.host.showSheet("into")
            }
            LinkButton {
                objectName: "programOpen"
                visible: program.isProgram
                text: qsTr("Open in Qt Creator")
                enabled: program.host.needs.creator.length > 0
                onClicked: program.host.openInCreator(program.folder)
                Accessible.description: enabled ? "" : program.host.noCreator
                ToolTip.visible: hovered && !enabled
                ToolTip.text: program.host.noCreator
            }
            LinkButton { objectName: "programShow"; visible: program.hasFolder; text: qsTr("Show in folder"); onClicked: program.host.showFolder(program.folder) }
            LinkButton {
                objectName: "programGive"
                visible: program.isProgram && program.standing !== "no-telemetry"
                text: qsTr("Give it to others…")
                onClicked: program.host.showSheet("give", program.folder, program.name, program.cmakeTarget)
            }
            LinkButton {
                objectName: "programUndo"
                visible: program.undoes.length > 0 && !(happened.visible && program.said !== "presets-created" && program.said !== "undone")
                enabled: !program.undoBlocked && !program.busy
                text: Words.undoing(program.undoes)
                onClicked: program.undoIt()
            }
            LinkButton { objectName: "programRemove"; text: qsTr("Remove from the list"); onClicked: program.listing.takeOff(program.index) }
        }
    }
}
