// The tab "New program": what it is called, where it goes, what it can do. It asks and shows; what
// a choice means is ProgramMaker's, and what stands in its way are the script's words' states. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "Words.js" as Words

GridLayout {
    id: form
    // The window: its models, and what it does for this page.
    required property var host
    readonly property QtObject maker: host.maker
    readonly property QtObject needs: host.needs
    readonly property QtObject source: host.source
    readonly property bool wide: width >= Type.bodyPixels * 52
    readonly property real labels: Math.round(Type.bodyPixels * 6)
    readonly property alias nameField: nameEntry
        // The last one looked at stays while the next is asked.
    readonly property string problemsKey: JSON.stringify(maker.problems)
    readonly property var problems: JSON.parse(problemsKey)
    readonly property bool none: source.state === "none"
    readonly property bool fromFile: source.state === "file"
    readonly property bool listed: maker.watched > 0 && !none
    readonly property bool cannotAsk: needs.known && needs.rows.some(row => row.key === "python" && row.state !== "there")
    columns: wide ? 2 : 1
    columnSpacing: 2 * Type.sectionSpacing
    rowSpacing: Type.sectionSpacing

    function indexAbout(about) { return problems.findIndex(problem => problem.about === about) }
    // Pressed under one of them.
    function act(act, at) {
        if (act === "propose")
            maker.takeProposal(at)
        else
            host.act(act, problems[at])
        // The button goes with its problem; the keys stay beside where it was.
        Qt.callLater(() => { if (!host.activeFocusItem || host.activeFocusItem === host.contentItem) nameEntry.forceActiveFocus(Qt.TabFocusReason) })
    }

    component Caption: Label {
        color: Theme.textSecondary
        Layout.preferredWidth: form.labels
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 3
    }
    component Note: Label {
        textFormat: Text.PlainText
        color: Theme.textSecondary
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    component Entry: TextField {
        selectByMouse: true
        Layout.fillWidth: true
        // An Enter still held down from the menu does nothing.
        Keys.onReturnPressed: event => { if (!event.isAutoRepeat) form.host.create(false) }
        Keys.onEnterPressed: event => { if (!event.isAutoRepeat) form.host.create(false) }
    }
    component Trouble: ProblemBlock {
        property string about
        readonly property int at: form.indexAbout(about)
        said: at < 0 ? null : Words.problem(form.problems[at])
        Layout.fillWidth: true
        onChosen: act => form.act(act, at)
    }

    // The program: its name, its place, how it is joined to the device and to the libraries.
    GridLayout {
        columns: 2
        columnSpacing: Type.groupSpacing
        rowSpacing: Type.padding
        Layout.alignment: Qt.AlignTop
        Layout.fillWidth: true
        Layout.preferredWidth: 10

        Caption { text: qsTr("Name") }
        ColumnLayout {
            spacing: Type.spacing
            Entry {
                id: nameEntry
                objectName: "programName"
                Accessible.name: qsTr("Name of the program")
                maximumLength: 120
                Binding on text { value: form.maker.name }
                // The device's own name comes a moment after the window: it is selected too, so that typing replaces it.
                readonly property string offered: form.maker.name
                onOfferedChanged: Qt.callLater(() => { if (activeFocus && !form.maker.nameTyped) selectAll() })
                onTextEdited: {
                    form.host.waiting = ""
                    form.maker.name = text
                }
            }
            Note {
                objectName: "programNameNote"
                visible: !form.maker.nameTyped && form.source.name.length === 0 && (form.source.state === "device" || form.fromFile)
                text: form.fromFile ? qsTr("The file does not say what the device is called. Choose a name for the program.")
                                                   : qsTr("The device gives no name. Choose one for the program.")
            }
            Trouble { objectName: "nameProblem"; about: "name" }
        }
        Caption { text: qsTr("Folder") }
        ColumnLayout {
            spacing: Type.spacing
            RowLayout {
                spacing: Type.padding
                Entry {
                    objectName: "programFolder"
                    Accessible.name: qsTr("Folder the program's own is made in")
                    Binding on text { value: form.maker.folder }
                    onTextEdited: {
                        form.host.waiting = ""
                        form.maker.folder = text
                    }
                }
                Button {
                    objectName: "programBrowse"
                    text: qsTr("Browse…")
                    onClicked: form.host.act("browse")
                }
            }
            Note {
                objectName: "programTarget"
                visible: folderProblem.at < 0 && text.length > 0
                text: form.maker.slow ? qsTr("Checking the location…") : form.maker.target.length > 0 ? qsTr("Creates %1").arg(form.maker.target) : ""
                wrapMode: Text.WrapAnywhere
            }
            Trouble { id: folderProblem; objectName: "folderProblem"; about: "folder" }
        }

        Item { Layout.columnSpan: 2; implicitHeight: Type.spacing }
        Caption { text: qsTr("Connection") }
        ColumnLayout {
            spacing: Type.spacing
            RowLayout {
                spacing: Type.sectionSpacing
                CheckBox {
                    objectName: "programNetwork"
                    text: qsTr("Network")
                    leftPadding: 0
                    Binding on checked { value: form.maker.network }
                    onToggled: form.maker.network = checked
                }
                CheckBox {
                    objectName: "programSerial"
                    text: qsTr("Serial port")
                    leftPadding: 0
                    enabled: form.needs.serial
                    Binding on checked { value: form.maker.serialPort }
                    onToggled: form.maker.serialPort = checked
                }
            }
            Note { objectName: "noSerial"; visible: !form.needs.serial; text: qsTr("Serial port: the libraries were installed without it.") }
            Trouble { objectName: "connectionProblem"; about: "connection" }
        }
        Caption { text: qsTr("Works with") }
        ColumnLayout {
            spacing: Type.spacing
            WorksWith {
                objectName: "worksWith"
                firmware: form.source.firmware
                only: form.maker.onlyThisFirmware
                onChosen: only => form.maker.onlyThisFirmware = only
                Layout.fillWidth: true
            }
            Note {
                objectName: "inCpp"
                visible: form.maker.onlyThisFirmware && text.length > 0
                text: Words.inCpp(form.maker.inCpp)
            }
        }
        Caption { text: qsTr("Libraries") }
        Note { objectName: "programLibraries"; text: Words.libraries(form.needs); Layout.topMargin: 3 }
        Item { implicitWidth: 1; implicitHeight: 1 }
        LinkButton {
            objectName: "intoExisting"
            text: qsTr("Into a Qt program you have already…")
            Layout.leftMargin: -Type.tight
            onClicked: form.host.showSheet("into")
        }
    }

    // Its first window.
    ColumnLayout {
        spacing: Type.padding
        Layout.alignment: Qt.AlignTop
        Layout.fillWidth: true
        Layout.preferredWidth: 10
        CheckBox {
            objectName: "takeWatchlist"
            text: !form.listed ? qsTr("Take the Fields of the Watchlist, with a plot")
                : form.maker.watched === 1 ? qsTr("Take the 1 Field of the Watchlist, with a plot")
                : qsTr("Take the %L1 Fields of the Watchlist, with a plot").arg(form.maker.watched)
            leftPadding: 0
            enabled: form.listed
            Layout.fillWidth: true
            Binding on checked { value: form.listed && form.maker.takeWatchlist }
            onToggled: form.maker.takeWatchlist = checked
        }
        ProgramFields {
            id: fields
            objectName: "programFields"
            maker: form.maker
            curveColors: form.host.curveColors
            closed: form.none
            empty: form.none ? qsTr("The training thermostat has a window of its own: its temperature, a slider for the limit, and a plot.")
                 : form.cannotAsk ? qsTr("What each Field becomes is shown here once Python is there.")
                 : form.maker.watched === 0 ? qsTr("The Watchlist is empty. Tick Fields in the Device tree and they appear here. Or create the program now: its window then shows all the device has, as a tree.")
                 : form.maker.slow ? qsTr("Python has not answered yet…") : qsTr("Asking what each Field becomes…")
            Layout.fillWidth: true
            onPageRequested: place => form.host.openPage(place)
        }
        Trouble { objectName: "fieldsProblem"; about: "fields" }
        Note {
            objectName: "fieldsNote"
            visible: form.listed
            text: !form.maker.takeWatchlist ? qsTr("Its window then shows all the device has, as a tree.")
                : fields.picking ? qsTr("A ticked Field gets its own place, the other %L1 a line in a list beside the plot. %L2 is the most: untick one to tick another.")
                                       .arg(form.maker.fields.count - form.maker.placedCount).arg(form.maker.mostPlaced)
                : qsTr("Units and ranges are the device's own, read each time.")
        }
        Note {
            objectName: "fieldsLeftOut"
            visible: form.maker.leftOut > 0
            text: form.maker.leftOut === 1 ? qsTr("The last Field of the Watchlist is left out: one command does not take more.")
                                           : qsTr("The last %L1 Fields of the Watchlist are left out: one command does not take more.").arg(form.maker.leftOut)
        }
        ColumnLayout {
            spacing: 0
            Layout.topMargin: Type.tight
            CheckBox {
                objectName: "allowWriting"
                text: qsTr("Allow writing to the device")
                leftPadding: 0
                Layout.fillWidth: true
                Binding on checked { value: form.maker.allowWriting }
                onToggled: form.maker.allowWriting = checked
                Accessible.description: writingNote.text
            }
            Note {
                id: writingNote
                objectName: "writingNote"
                readonly property bool nothing: form.listed && form.maker.takeWatchlist && form.maker.fields.count > 0 && form.maker.writable === 0 && !form.maker.planning
                text: nothing ? (form.maker.fields.count === 1 ? qsTr("This one cannot be written. It is for what you add later.")
                                                               : qsTr("None of these %L1 can be written. It is for what you add later.").arg(form.maker.fields.count))
                    : form.maker.allowWriting ? qsTr("A slider sends its value when you let it go, not while it moves.")
                                              : qsTr("It only shows values and calls no Command.")
            }
        }
        CheckBox {
            objectName: "programExamples"
            text: qsTr("Examples in C++ and JavaScript")
            leftPadding: 0
            Layout.fillWidth: true
            Layout.topMargin: Type.tight
            Binding on checked { value: form.maker.examples }
            onToggled: form.maker.examples = checked
        }
    }
}
