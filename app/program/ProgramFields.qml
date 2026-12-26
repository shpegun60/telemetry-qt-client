// What each Field of the Watchlist becomes in the window of the program, as the script says it. MIT.
//
// Up to 12 each has a place of its own, and only its curve is chosen here. Of more, a tick before
// each says which 12; the rest stand in a list of the program. Then the table is one stop of Tab:
// Up and Down take a row, Left and Right one of its two boxes, Space ticks it.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import "Words.js" as Words

Rectangle {
    id: table
    // ProgramMaker.
    required property QtObject maker
    property var curveColors: []
    // What stands in the table instead of rows; with `closed` there are none, whatever the script says.
    property string empty: ""
    property bool closed: false
    onClosedChanged: look()
    signal pageRequested(string place)
    readonly property bool picking: !closed && maker.fields.count > maker.mostPlaced
    readonly property bool on: maker.takeWatchlist
    readonly property int shownRows: 16
    readonly property real firstColumn: Type.groupSpacing + (picking ? Type.checkSize + Type.padding : 0)
    readonly property real plotWidth: Type.bodyPixels * 2.8 + (list.interactive ? bar.width : 0)
    readonly property real saidAt: Math.round(Math.min(width * 0.36, Type.bodyPixels * 13) + (picking ? Type.checkSize : 0))
    readonly property int callable: maker.commands + maker.services
    color: Theme.surfaceWindow
    border.color: list.activeFocus ? Theme.focusRing : Theme.outlineVariant
    border.width: list.activeFocus ? 2 : 1
    radius: Type.radius
    implicitHeight: all.implicitHeight + 2

    // Which rows the filter leaves, by their places in the model; the ticks do not make the list anew.
    property int told: 0
    property var places: []
    function look() {
        const words = filter.text.trim().toLocaleLowerCase().split(/\s+/).filter(word => word.length > 0)
        const found = []
        for (let at = 0; !closed && at < maker.fields.count; ++at) {
            const path = String(maker.fields.get(at).path).toLocaleLowerCase()
            if (words.every(word => path.indexOf(word) >= 0))
                found.push(at)
        }
        if (found.join() !== places.join())
            places = found
        ++told
    }
    Component.onCompleted: look()
    Connections {
        target: table.maker.fields
        function onCountChanged() { table.look() }
        function onDataChanged() { table.look() }
        function onModelReset() { table.look() }
        function onRowsMoved() { table.look() }
    }

    component Letters: Label {
        anchors.centerIn: parent
        font.family: Type.fixedFamily
        font.pointSize: Type.caption
        color: Theme.textSecondary
    }
    // A small picture of the control: decoration, the words beside it say the same.
    component Mark: Item {
        id: mark
        property string kind
        width: 22
        height: 14
        Accessible.ignored: true
        Letters { visible: mark.kind === "number" || mark.kind === "entry"; text: "12" }
        Letters { visible: mark.kind === "word"; text: "ab" } // untranslated: a picture of a word
        Rectangle { visible: mark.kind === "slider"; anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 2; radius: 1; color: Theme.outline }
        Rectangle { visible: mark.kind === "slider"; anchors.verticalCenter: parent.verticalCenter; x: 11; width: 8; height: 8; radius: 4; color: Theme.textSecondary }
        Rectangle {
            visible: mark.kind === "list" || mark.kind === "check"
            anchors.centerIn: parent
            width: mark.kind === "list" ? 20 : 12
            height: 12
            radius: 2
            color: "transparent"
            border.color: Theme.outline
            Letters {
                readonly property bool arrow: mark.kind === "list"
                anchors.horizontalCenterOffset: arrow ? 5 : 0
                text: arrow ? "▾" : "✓"
                font.pointSize: Type.caption * 0.65
            }
        }
    }
    component Tick: CheckBox {
        padding: 0
        implicitWidth: Type.checkSize
        implicitHeight: Type.checkSize
        focusPolicy: table.picking ? Qt.NoFocus : Qt.StrongFocus
    }
    component Head: Label {
        anchors.verticalCenter: parent.verticalCenter
        font.pointSize: Type.caption
        color: Theme.textSecondary
    }

    Column {
        id: all
        x: 1
        y: 1
        width: parent.width - 2
        RowLayout {
            visible: table.picking
            x: Type.padding
            width: parent.width - 2 * x
            height: visible ? Type.controlHeight + 2 * Type.padding : 0
            spacing: Type.groupSpacing
            TextField {
                id: filter
                objectName: "fieldsFilter"
                placeholderText: qsTr("Find by name")
                Accessible.name: qsTr("Find by name")
                Layout.fillWidth: true
                onTextChanged: table.look()
                Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason)
            }
            Label {
                objectName: "fieldsTicked"
                text: qsTr("%L1 of %L2 ticked").arg(table.maker.placedCount).arg(table.maker.mostPlaced)
                color: Theme.textSecondary
            }
        }
        Item {
            width: parent.width
            height: Type.rowHeight
            Head { x: table.firstColumn; text: qsTr("Field") }
            Head { x: table.saidAt; text: qsTr("In the window") }
            Head { visible: list.count > 0; x: parent.width - table.plotWidth; text: qsTr("Plot") }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.outlineVariant }
        }
        ListView {
            id: list
            objectName: "fieldsList"
            // The box of the row that Space ticks: the place's, or the curve's.
            property bool onPlot: false
            width: parent.width
            height: visible ? Math.min(count, table.shownRows) * Type.rowHeight : 0
            visible: count > 0
            clip: interactive
            interactive: count > table.shownRows
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            model: table.places
            activeFocusOnTab: table.picking
            keyNavigationEnabled: table.picking
            highlightMoveDuration: 0
            currentIndex: table.picking ? 0 : -1
            Accessible.role: Accessible.List
            Accessible.name: qsTr("What each Field becomes")
            Keys.onLeftPressed: onPlot = false
            Keys.onRightPressed: onPlot = true
            Keys.onSpacePressed: if (currentItem) currentItem.tick(onPlot)
            ScrollBar.vertical: ScrollBar { id: bar; policy: list.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
            delegate: Rectangle {
                id: row
                required property int modelData
                required property int index
                readonly property var field: { void table.told; return table.maker.fields.get(modelData) || ({}) }
                readonly property bool shows: table.on && field.becomes !== "nothing" && field.becomes !== "line"
                readonly property bool current: list.activeFocus && ListView.isCurrentItem
                function tick(plot) {
                    if (plot ? field.plotable && table.on : field.canPlace && table.on)
                        plot ? table.maker.setPlotted(field.path, !field.plot) : table.maker.setPlaced(field.path, !field.placed)
                }
                objectName: "field_" + (field.path || "")
                width: ListView.view.width
                height: Type.rowHeight
                color: current ? Theme.stateSelectedInactive : index % 2 ? Theme.surfaceAlternate : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: Words.fieldSpoken(field)
                Accessible.description: [table.picking && field.placed ? qsTr("ticked") : "", field.plot ? qsTr("on the plot") : ""].filter(words => words.length > 0).join(", ")

                Tick {
                    objectName: "fieldPlace"
                    visible: table.picking && row.field.becomes !== "nothing"
                    x: Type.groupSpacing
                    anchors.verticalCenter: parent.verticalCenter
                    enabled: table.on && !!row.field.canPlace
                    Binding on checked { value: !!row.field.placed }
                    onToggled: table.maker.setPlaced(row.field.path, checked)
                    Accessible.name: qsTr("%1, a place of its own").arg(row.field.path || "")
                }
                PathLabel {
                    x: table.firstColumn
                    width: table.saidAt - x - Type.groupSpacing
                    anchors.verticalCenter: parent.verticalCenter
                    path: row.field.path || ""
                    leafColor: table.on ? Theme.textPrimary : Theme.textDisabled
                }
                Mark {
                    id: mark
                    visible: row.shows
                    x: table.saidAt
                    anchors.verticalCenter: parent.verticalCenter
                    kind: row.field.becomes || ""
                }
                Label {
                    id: said
                    objectName: "fieldSaid"
                    readonly property real room: parent.width - x - (link.visible ? link.width + 2 * Type.spacing : table.plotWidth + Type.spacing)
                    x: mark.visible ? mark.x + mark.width + Type.groupSpacing : table.saidAt
                    width: Math.max(0, Math.min(implicitWidth, room))
                    anchors.verticalCenter: parent.verticalCenter
                    text: Words.field(row.field)
                    textFormat: Text.PlainText
                    color: !table.on ? Theme.textDisabled : row.shows ? Theme.textPrimary : Theme.textMuted
                    elide: Text.ElideRight
                    HoverHandler { id: over }
                    ToolTip.visible: over.hovered && truncated
                    ToolTip.text: text
                }
                LinkButton {
                    id: link
                    objectName: "fieldDraw"
                    visible: row.field.why === "array"
                    x: said.x + said.width + Type.spacing
                    height: parent.height
                    focusPolicy: table.picking ? Qt.NoFocus : Qt.StrongFocus
                    text: qsTr("Draw them…")
                    onClicked: table.pageRequested("arrays")
                }
                Tick {
                    objectName: "fieldPlot"
                    visible: !!row.field.plotable || !!row.field.plot
                    x: parent.width - table.plotWidth
                    anchors.verticalCenter: parent.verticalCenter
                    enabled: table.on && !!row.field.plotable
                    Binding on checked { value: !!row.field.plot }
                    onToggled: table.maker.setPlotted(row.field.path, checked)
                    Accessible.name: qsTr("%1, on the plot").arg(row.field.path || "")
                    Rectangle {
                        visible: row.current && list.onPlot
                        anchors { fill: parent; margins: -3 }
                        radius: 3
                        color: "transparent"
                        border { width: 2; color: Theme.focusRing }
                    }
                }
                // The colour the curve has in the program.
                Rectangle {
                    objectName: "fieldCurve"
                    visible: table.on && row.field.curve >= 0 && table.curveColors.length > 0
                    x: parent.width - table.plotWidth + Type.checkSize + Type.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    width: 12
                    height: 2
                    color: visible ? table.curveColors[row.field.curve % table.curveColors.length] : "transparent"
                }
                Rectangle {
                    visible: row.current && !list.onPlot
                    x: Type.groupSpacing - 3
                    anchors.verticalCenter: parent.verticalCenter
                    width: Type.checkSize + 6
                    height: width
                    radius: 3
                    color: "transparent"
                    border { width: 2; color: Theme.focusRing }
                }
            }
        }
        Label {
            objectName: "fieldsEmpty"
            visible: list.count === 0
            width: parent.width
            padding: Type.groupSpacing
            text: filter.text.length > 0 && table.picking ? qsTr("No Field is called so.") : table.empty
            textFormat: Text.PlainText
            color: Theme.textSecondary
            wrapMode: Text.Wrap
        }
        Item {
            objectName: "callsRow"
            visible: table.callable > 0 && list.count > 0
            width: parent.width
            height: visible ? Type.rowHeight + 3 : 0
            Label {
                objectName: "callsText"
                x: table.firstColumn
                width: table.saidAt - x - Type.spacing
                height: Type.rowHeight
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                text: [table.maker.commands === 0 ? "" : table.maker.commands === 1 ? qsTr("1 Command") : qsTr("%L1 Commands").arg(table.maker.commands),
                       table.maker.services === 0 ? "" : table.maker.services === 1 ? qsTr("1 Service") : qsTr("%L1 Services").arg(table.maker.services)]
                      .filter(words => words.length > 0).join(", ")
                color: Theme.textMuted
            }
            Label {
                id: notTaken
                x: Math.max(table.saidAt, table.firstColumn + 2)
                height: Type.rowHeight
                verticalAlignment: Text.AlignVCenter
                text: qsTr("not taken")
                color: Theme.textMuted
            }
            LinkButton {
                objectName: "addButton"
                x: notTaken.x + notTaken.width + Type.spacing
                text: qsTr("Add a button…")
                onClicked: table.pageRequested("button")
            }
        }
    }
}
