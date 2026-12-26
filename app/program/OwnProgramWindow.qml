// "Your own Qt program": makes a Qt program for the device that is connected, and shows which of the
// programs made before need an update after a new firmware. MIT.
//
// The window decides nothing and writes nothing: ProgramMaker asks the script, OwnPrograms changes
// device\descriptor.bin after a button, ProgramNeeds looks for Python, Qt and the libraries. Nothing
// is asked, read or started before the window was opened. It never disconnects by itself, never runs
// git, a build or the program, and changes no variable of the environment.
// Design: doc/OWN_PROGRAM_WINDOW.md.
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Telemetry
import Telemetry.UX
import "Words.js" as Words

TelemetryWindow {
    id: window
    objectName: "ownProgramWindow"
    // ProgramSource, ProgramMaker, ProgramNeeds and OwnPrograms.
    required property QtObject source
    required property QtObject maker
    required property QtObject needs
    required property QtObject programs
    // The connection's controller: closeConnection() is what Disconnect does.
    required property QtObject controller
    // The plot's colours, by a curve's place: a program made here has the same.
    property var curveColors: []

    readonly property bool mine: tabs.currentIndex === 1
    readonly property bool created: maker.state === "created"
    // Create was pressed, or Enter, before the script had said what is in the way of these choices:
    // "create" or "open", done once it has.
    property string waiting: ""
    // It is for the device or the file that was there: with another one it has to be asked for again.
    readonly property string from: [source.state, source.file, source.reading].join()
    onFromChanged: waiting = ""
    // Where the device was when Create was pressed: it goes with the connection.
    property var made: ({ place: "", training: false, inside: false, open: false, link: ({}), fromDevice: false })
    // The emulated device is a part of the client: no other program reaches it, so there is nothing to let go.
    readonly property bool emulated: source.linked && source.link.method === "emulated"
    // A program that Qt Creator is about to open while the client holds the device.
    property string opening: ""
    // What did not open, in words.
    property string notOpened: ""
    readonly property string noCreator: qsTr("Qt Creator was not found on this computer. Open CMakeLists.txt of the program in the editor you use.")
    title: qsTr("Your own Qt program")
    width: 880
    height: 660
    minimumWidth: 520
    minimumHeight: 420
    font.pointSize: Type.body

    Binding { target: window.maker; property: "active"; value: window.visible }
    Binding { target: window.programs; property: "active"; value: window.visible }

    // Shows it: on one of its tabs, or on the one it had; with a file descriptor.bin where no
    // device is connected.
    function show(tab, file) {
        if (file && String(file).length > 0 && source.state !== "device")
            source.useFile(file)
        if (tab)
            tabs.currentIndex = tab === "mine" ? 1 : 0
        const first = !visible
        visible = true
        raise()
        requestActivate()
        if (first)
            needs.lookAgain()
        Qt.callLater(focusFirst)
    }
    function focusFirst() {
        if (mine)
            return list.focusFirst()
        if (created)
            return openButton.forceActiveFocus(Qt.TabFocusReason)
        form.nameField.forceActiveFocus(Qt.TabFocusReason)
        form.nameField.selectAll()
    }
    function changeTab(tab) {
        if (!maker.busy) {
            tabs.currentIndex = tab
            focusFirst()
        }
    }
    onMineChanged: page.contentY = 0
    // What was asked for and waited goes with the window: nobody sees it when it is opened again.
    onVisibleChanged: if (!visible) waiting = opening = ""
    // Looked at again when it comes to the front: a folder may have moved, something been installed.
    onActiveChanged: {
        if (!active || !visible)
            return
        programs.check()
        if (!needs.known || needs.looking)
            return
        if (!needs.complete)
            needs.lookAgain()
        else if (!maker.busy && !created)
            maker.planAgain()
    }

    // --- What a button of a page asks for ---
    function act(act, facts) {
        switch (act) {
        case "file": descriptionDialog.open(); break
        case "device": source.useDevice(); break
        case "browse":
            folderDialog.currentFolder = urlOf(maker.folder)
            folderDialog.open()
            break
        case "look":
            needs.lookAgain()
            maker.planAgain()
            break
        case "add": // the folder that stands in the way is a program of the person's
            tabs.currentIndex = 1
            programs.add(urlOf(facts.folder))
            break
        case "add-other":
            tabs.currentIndex = 1
            programDialog.row = -1
            programDialog.open()
            break
        case "find":
            programDialog.row = facts.row
            programDialog.open()
            break
        case "new": changeTab(0); break
        }
    }
    function urlOf(path) {
        const forward = String(path).replace(/\\/g, "/")
        return "file://" + (forward.startsWith("/") ? "" : "/") + encodeURI(forward).replace(/#/g, "%23").replace(/\?/g, "%3F")
    }
    function letGo() {
        controller.closeConnection()
        if (created && !mine)
            openButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function openPage(place) { openAddress(Words.page + (Words.places[place] || "")) }
    // A check stands in for the browser.
    property var openAddress: address => Qt.openUrlExternally(address)
    function showSheet(kind, folder, name, target) {
        sheet.active = true
        sheet.item.show(kind, folder, name, target)
    }
    function showFolder(folder) {
        notOpened = ""
        needs.showFolder(folder)
    }
    // Qt Creator covers this window, and with it the word that the device talks to one program.
    function openInCreator(folder) {
        notOpened = ""
        if (source.linked && !emulated) {
            opening = folder
            Qt.callLater(() => letGoAndOpen.forceActiveFocus(Qt.TabFocusReason))
        } else {
            needs.openInCreator(folder)
        }
    }
    function openAsked(disconnecting) {
        const folder = opening
        opening = ""
        focusFirst()
        if (disconnecting)
            controller.closeConnection()
        needs.openInCreator(folder)
    }
    function create(open) {
        if (maker.busy || created || source.reading)
            return
        waiting = open ? "open" : "create"
        goOn()
    }
    function goOn() {
        if (waiting.length === 0 || maker.planning || !needs.known)
            return
        const open = waiting === "open"
        waiting = ""
        if (!maker.canCreate)
            return
        const device = source.state === "device"
        made = { place: device ? source.place : "", training: source.state === "none", inside: device && emulated, open: open,
                 link: device ? source.link : {}, fromDevice: device }
        maker.create()
    }
    Connections {
        target: window.maker
        function onChanged() { window.goOn() }
    }
    Connections {
        target: window.needs
        function onChanged() { window.goOn() }
        function onOpened(what, folder, done) {
            window.notOpened = done ? "" : what === "creator"
                ? qsTr("Qt Creator did not open. Open %1 in it yourself.").arg(Words.nativePath(folder + "/CMakeLists.txt")) // untranslated: the name of a file
                : qsTr("The folder did not open. It is %1.").arg(Words.nativePath(folder))
        }
    }
    readonly property string outcome: maker.busy ? "busy" : maker.state
    onOutcomeChanged: {
        if (!visible || outcome === "busy")
            return
        if (outcome === "created") {
            page.contentY = 0
            page.Accessible.announce(qsTr("%1 is created").arg(maker.facts.name))
            Qt.callLater(focusFirst)
            if (made.open)
                openInCreator(maker.facts.folder)
        } else if (outcome.length > 0) {
            // The buttons were gone while it was made.
            page.contentY = 0
            Qt.callLater(() => createButton.forceActiveFocus(Qt.TabFocusReason))
        }
    }

    // --- Keys ---
    // It stays until the files are made, but not without the client's window: Qt asks every window before it quits.
    onClosing: close => { if (maker.busy && (!transientParent || transientParent.visible)) close.accepted = false }
    Shortcut {
        sequence: "Escape"
        // A sheet closes itself; while files are being made Esc does nothing.
        enabled: !window.maker.busy && !(sheet.item && sheet.item.opened)
        onActivated: {
            if (window.opening.length === 0)
                return window.close()
            window.opening = ""
            window.focusFirst()
        }
    }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+Shift+Tab"]; onActivated: window.changeTab(window.mine ? 0 : 1) } // untranslated: keys
    Shortcut { sequence: "Ctrl+PgUp"; onActivated: window.changeTab(0) }
    Shortcut { sequence: "Ctrl+PgDown"; onActivated: window.changeTab(1) }
    // What the keys come to is on show.
    onActiveFocusItemChanged: page.reveal(activeFocusItem)

    FileDialog {
        id: descriptionDialog
        objectName: "descriptionDialog"
        title: qsTr("Open a device's descriptor.bin")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("A device's description (*.bin)"), qsTr("All files (*)")]
        onAccepted: window.source.useFile(selectedFile)
    }
    FolderDialog {
        id: folderDialog
        objectName: "programFolderDialog"
        title: qsTr("Choose the folder for the program")
        onAccepted: window.maker.chooseFolder(selectedFolder)
    }
    FolderDialog {
        id: programDialog
        objectName: "addProgramDialog"
        // The row that is looked for; -1 for one more.
        property int row: -1
        title: row < 0 ? qsTr("Choose the folder of a program") : qsTr("Choose where the program is now")
        onAccepted: row < 0 ? window.programs.add(selectedFolder) : window.programs.find(row, selectedFolder)
    }
    FolderDialog {
        id: needDialog
        objectName: "needFolderDialog"
        property string key: ""
        title: key === "qt" ? qsTr("Choose the folder of Qt") : qsTr("Choose the folder of the libraries") // untranslated: qt is a name
        onAccepted: window.needs.choose(key, selectedFolder)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        // Enter on a button is that button, as Space is; a held one does nothing.
        Keys.onPressed: event => {
            const at = window.activeFocusItem
            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && at && typeof at.click === "function" && !at.checkable) {
                event.accepted = true
                if (!event.isAutoRepeat)
                    at.click()
            }
        }

        // The device: what a program is made from, and what each one is compared with.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: device.implicitHeight + 2 * Type.columnGap
            color: Theme.surfaceBar
            RowLayout {
                id: device
                readonly property var said: Words.header(window.source, window.mine) || ({ title: "", text: "", button: "", act: "" })
                // While a file is read, from a drive that may never answer, the device is the way back too.
                readonly property bool back: window.source.reading && window.source.canUseDevice
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: Type.sectionSpacing; rightMargin: Type.sectionSpacing }
                spacing: Type.sectionSpacing
                ColumnLayout {
                    spacing: Type.tight
                    Label {
                        objectName: "sourceTitle"
                        text: device.said.title
                        textFormat: Text.PlainText
                        font.pointSize: Type.heading
                        font.weight: Type.headingWeight
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    Label {
                        objectName: "sourceText"
                        text: window.source.reading ? qsTr("Reading the file…") : device.said.text
                        textFormat: Text.PlainText
                        color: Theme.textSecondary
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }
                Button {
                    objectName: "sourceButton"
                    text: device.back ? qsTr("Use the connected device") : device.said.button
                    onClicked: window.act(device.back ? "device" : device.said.act)
                }
            }
        }
        TabBar {
            id: tabs
            objectName: "programTabs"
            Layout.fillWidth: true
            leftPadding: Type.sectionSpacing
            enabled: !window.maker.busy
            background: Rectangle {
                color: Theme.surfaceBar
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.outlineVariant }
            }
            TabButton { objectName: "newTab"; text: qsTr("New program"); width: implicitWidth }
            TabButton {
                objectName: "mineTab"
                text: window.programs.count > 0 ? qsTr("Your programs %L1").arg(window.programs.count) : qsTr("Your programs")
                width: implicitWidth
            }
        }
        Flickable {
            id: page
            objectName: "programPage"
            readonly property real margin: Type.sectionSpacing
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: content.implicitHeight + 2 * margin
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { objectName: "pageBar"; policy: ScrollBar.AlwaysOn; visible: page.contentHeight > page.height }
            function reveal(item) {
                let at = item
                while (at && at !== content)
                    at = at.parent
                if (!at || item === content)
                    return
                const top = item.mapToItem(content, 0, 0).y + margin
                const bottom = top + Math.min(item.height, height - 2 * Type.padding)
                if (top - Type.padding < contentY)
                    contentY = Math.max(0, top - Type.padding)
                else if (bottom + Type.padding > contentY + height)
                    contentY = Math.min(contentHeight - height, bottom + Type.padding - height)
            }
            ColumnLayout {
                id: content
                x: page.margin
                y: page.margin
                width: page.width - 2 * page.margin
                spacing: Type.sectionSpacing
                ProblemBlock {
                    objectName: "notOpened"
                    said: window.notOpened.length > 0 ? { title: "", text: window.notOpened, actions: [] } : null
                    Layout.fillWidth: true
                }
                ProblemBlock {
                    objectName: "notCreated"
                    visible: key.length > 0 && !window.mine
                    said: window.maker.state.length > 0 && !window.created && !window.maker.busy
                        ? Words.notCreated(window.maker.state, window.maker.facts, window.maker.facts.name || window.maker.name) : null
                    Layout.fillWidth: true
                }
                ProblemBlock {
                    objectName: "scriptProblem"
                    // What the form has no place for. The libraries have the list below, while it says that they are missing.
                    readonly property int at: form.problems.findIndex(problem => problem.about === "script" || problem.about === "libraries" && window.needs.complete)
                    visible: key.length > 0 && !window.mine && !window.created
                    said: at < 0 ? null : Words.problem(form.problems[at])
                    Layout.fillWidth: true
                    onChosen: act => form.act(act, at)
                }
                MissingThings {
                    objectName: "missingThings"
                    needs: window.needs
                    visible: !window.mine && !window.created && window.needs.known && window.needs.missingCount > 0
                    Layout.fillWidth: true
                    onPageRequested: key => window.openAddress(Words.downloads[key])
                    onFolderRequested: key => {
                        needDialog.key = key
                        needDialog.open()
                    }
                }
                NewProgram {
                    id: form
                    objectName: "newProgram"
                    host: window
                    visible: !window.mine && !window.created
                    enabled: !window.maker.busy
                    Layout.fillWidth: true
                }
                ProgramCreated {
                    objectName: "programCreated"
                    host: window
                    place: window.made.place
                    training: window.made.training
                    inside: window.made.inside
                    visible: !window.mine && window.created
                    Layout.fillWidth: true
                }
                OwnProgramList {
                    id: list
                    objectName: "programList"
                    host: window
                    visible: window.mine
                    Layout.fillWidth: true
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.max(Type.controlHeight, question.visible ? question.implicitHeight : 0) + 2 * Type.columnGap
            color: Theme.surfaceBar
            Rectangle { width: parent.width; height: 1; color: Theme.outlineVariant }
            RowLayout {
                id: question
                visible: window.opening.length > 0
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: Type.sectionSpacing; rightMargin: Type.sectionSpacing }
                spacing: Type.groupSpacing
                Label {
                    objectName: "openingText"
                    text: (window.created && !window.mine && window.made.open ? qsTr("%1 is created.").arg(window.maker.facts.name) + " " : "")
                          + qsTr("Disconnect here before Qt Creator opens? The device talks to one program at a time.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Accessible.role: Accessible.AlertMessage
                }
                Button {
                    id: letGoAndOpen
                    objectName: "disconnectAndOpen"
                    text: qsTr("Disconnect and open")
                    highlighted: true
                    onClicked: window.openAsked(true)
                }
                Button { objectName: "onlyOpen"; text: qsTr("Only open"); onClicked: window.openAsked(false) }
            }
            RowLayout {
                visible: !question.visible
                anchors { fill: parent; leftMargin: Type.columnGap; rightMargin: Type.sectionSpacing }
                spacing: Type.groupSpacing
                LinkButton {
                    objectName: "byHand"
                    text: qsTr("The same by hand")
                    enabled: !window.maker.busy
                    onClicked: window.showSheet("byHand")
                }
                Item { Layout.fillWidth: true }
                Label {
                    objectName: "creatingText"
                    visible: window.maker.busy
                    text: qsTr("Creating %1…").arg(window.maker.name)
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                    Layout.maximumWidth: Type.bodyPixels * 20
                }
                ProgressLine { objectName: "creatingLine"; visible: window.maker.busy; running: window.maker.busy; Layout.preferredWidth: 120; description: qsTr("Creating %1").arg(window.maker.name) }
                Button {
                    id: createButton
                    objectName: "createButton"
                    visible: !window.mine && !window.created && !window.maker.busy
                    text: qsTr("Create")
                    highlighted: true
                    enabled: !window.source.reading && (window.maker.canCreate || window.maker.planning && window.needs.complete && form.problems.length === 0)
                    onClicked: window.create(false)
                }
                Button {
                    objectName: "createAndOpenButton"
                    visible: createButton.visible
                    text: qsTr("Create and open in Qt Creator")
                    enabled: createButton.enabled && window.needs.creator.length > 0
                    onClicked: window.create(true)
                    Accessible.description: window.needs.creator.length > 0 ? "" : window.noCreator
                    ToolTip.visible: hovered && window.needs.known && window.needs.creator.length === 0
                    ToolTip.text: window.noCreator
                }
                Button {
                    id: openButton
                    objectName: "openButton"
                    visible: !window.mine && window.created
                    text: qsTr("Open in Qt Creator")
                    highlighted: true
                    enabled: window.needs.creator.length > 0
                    onClicked: window.openInCreator(window.maker.facts.folder)
                    Accessible.description: enabled ? "" : window.noCreator
                    ToolTip.visible: hovered && !enabled
                    ToolTip.text: window.noCreator
                }
                Button { objectName: "showButton"; visible: openButton.visible; text: qsTr("Show in folder"); onClicked: window.showFolder(window.maker.facts.folder) }
                Button {
                    objectName: "anotherButton"
                    visible: openButton.visible
                    text: qsTr("Make another")
                    onClicked: {
                        window.maker.again()
                        Qt.callLater(window.focusFirst)
                    }
                }
                Button { objectName: "addProgram"; visible: window.mine; text: qsTr("Add a program…"); onClicked: window.act("add-other") }
            }
        }
    }
    // Made when it is first asked for.
    Loader {
        id: sheet
        active: false
        sourceComponent: HandSheet { host: window }
    }
}
