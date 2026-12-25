// Disconnected with nothing watched: the project to work in while none is
// open, then where to connect, built from the open project's connection,
// Recent and the connection methods. A click on a connection or on a method
// without settings connects; nothing connects by itself. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import "Format.js" as Format

Rectangle {
    id: card
    required property QtObject controller
    required property QtObject session
    // The project (ProjectState), the recent ones (RecentProjects), the
    // connection the open one was last used with ({method, settings, label}),
    // and New and Open.
    property QtObject project: null
    property QtObject projects: null
    property var projectConnection: null
    property Action newProjectAction
    property Action openProjectAction
    readonly property bool projectShown: !!project && !project.active && !!projects && !controller.recoveryPending
    readonly property bool usedShown: !!project && project.active && !!projectConnection &&
                                      !controller.recoveryPending && controller.methodById(projectConnection.method) !== null
    signal projectRequested(string path)

    objectName: "startCard"
    color: Theme.surfaceWindow

    // A section label: sentence case, the caption step, medium weight.
    component SectionLabel: Label {
        color: Theme.textSecondary
        font.pointSize: Type.caption
        font.weight: Type.headingWeight
    }

    // A row of the card; the one of the device being connected says how that
    // goes while the others wait, and stays marked when it failed - wherever
    // the attempt was started, and wherever the row has moved to since. A
    // marked row draws all its text in the selected foreground.
    component StartRow: ListRow {
        id: startRow
        property string caption
        property string detail
        // The last attempt was to this row's device.
        property bool attempted: false
        readonly property bool connectingHere: attempted && card.session.connecting
        text: qsTr("%2, %1").arg(detail).arg(caption)
        Layout.fillWidth: true
        enabled: !card.controller.linkBusy && !card.controller.recoveryPending
        highlighted: attempted && !card.controller.linkBusy && card.controller.failure.length > 0
        // The name, its description right after it, and on hover what a
        // click does: the row reads as one thing to press.
        contentItem: RowLayout {
            spacing: Type.groupSpacing
            Label {
                Layout.alignment: Qt.AlignBaseline
                Layout.maximumWidth: implicitWidth
                Layout.minimumWidth: Math.min(implicitWidth, Type.bodyPixels * 6)
                Layout.fillWidth: true
                text: startRow.caption
                color: startRow.highlighted ? Theme.selectedForeground
                     : startRow.enabled || startRow.connectingHere ? Theme.textPrimary : Theme.textDisabled
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
            Label {
                Layout.alignment: Qt.AlignBaseline
                Layout.fillWidth: true
                text: startRow.connectingHere ? card.controller.connectingText : startRow.detail
                color: startRow.highlighted ? Theme.selectedForeground
                     : startRow.connectingHere ? Theme.info
                     : !startRow.enabled ? Theme.textDisabled : Theme.textMuted
                font.pointSize: Type.caption
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
            Label {
                objectName: "startRowAction"
                Layout.alignment: Qt.AlignBaseline
                visible: (startRow.hovered || startRow.framed) && startRow.enabled && !startRow.connectingHere
                text: qsTr("Connect ›")
                color: startRow.highlighted ? Theme.selectedForeground : Theme.textSecondary
                font.pointSize: Type.caption
                Accessible.ignored: true
            }
        }
    }

    // What the keyboard goes to is brought into sight, with the row next to it.
    // Not what a press gives the focus to: moved away before the release, it
    // would lose its click. How the focus came is known in the next turn.
    readonly property Item keysOn: Window.activeFocusItem
    onKeysOnChanged: Qt.callLater(card.revealKeys)
    function revealKeys() {
        let at = keysOn
        while (at && at !== content)
            at = at.parent
        if (!at || !(keysOn.framed || keysOn.visualFocus))
            return
        const top = keysOn.mapToItem(scroller.contentItem, 0, 0).y - Type.rowHeight
        const bottom = top + keysOn.height + 2 * Type.rowHeight
        scroller.contentY = Math.max(0, Math.min(top, Math.max(scroller.contentY, bottom - scroller.height),
                                                 scroller.contentHeight - scroller.height))
    }

    // Centred while it fits, scrolled when the projects and connections do not.
    Flickable {
        id: scroller
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, content.implicitHeight + 2 * Type.groupSpacing)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            id: content
            x: (scroller.width - width) / 2
            y: Math.max(Type.groupSpacing, (scroller.height - implicitHeight) / 2)
            width: Math.min(scroller.width - 48, 480)
            spacing: Type.tight
            // No project open: which one to work in, before where to connect.
            Label {
                objectName: "startProjectHeading"
                visible: card.projectShown
                text: qsTr("Open a project")
                font.pointSize: Type.heading
                font.weight: Type.headingWeight
                color: Theme.textPrimary
                Layout.bottomMargin: Type.padding
            }
            Label {
                objectName: "startProjectEmpty"
                visible: card.projectShown && recentProjects.count === 0
                Layout.fillWidth: true
                text: qsTr("A project keeps your recordings, files and Watchlist together.")
                wrapMode: Text.Wrap
                color: Theme.textSecondary
            }
            RecentProjectRows {
                id: recentProjects
                objectName: "startRecentProjects"
                Layout.fillWidth: true
                visible: card.projectShown && count > 0
                projects: card.projects
                shown: 5
                onOpenRequested: function(path) { card.projectRequested(path) }
                onEmptied: newProject.forceActiveFocus(Qt.TabFocusReason)
            }
            RowLayout {
                visible: card.projectShown
                spacing: Type.groupSpacing
                Layout.bottomMargin: Type.groupSpacing
                LinkButton {
                    id: newProject
                    objectName: "startNewProject"
                    action: card.newProjectAction
                    text: qsTr("New project…")
                    tint: Theme.accent
                    enabled: !!card.newProjectAction && card.newProjectAction.enabled
                }
                LinkButton {
                    objectName: "startOpenProject"
                    action: card.openProjectAction
                    text: qsTr("Open project…")
                    tint: Theme.accent
                    enabled: !!card.openProjectAction && card.openProjectAction.enabled
                }
            }
            Label {
                objectName: "startHeading"
                text: card.controller.recoveryPending ? qsTr("Connection dropped") : qsTr("Connect to a device")
                font.pointSize: Type.heading
                font.weight: Type.headingWeight
                color: Theme.textPrimary
                Layout.bottomMargin: Type.padding
            }
            Label {
                objectName: "startFailure"
                Layout.fillWidth: true
                Layout.bottomMargin: Type.padding
                visible: card.controller.failure.length > 0
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: Theme.error
                text: qsTr("The last attempt failed: %1").arg(card.controller.failure)
            }
            Label {
                objectName: "startProgress"
                Layout.fillWidth: true
                Layout.bottomMargin: Type.padding
                visible: text.length > 0
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                text: card.controller.progressText
            }
            // After a drop with a request in flight: one sentence, then the one
            // way forward, the primary button. The whole explanation stays in
            // the connection chip's tooltip.
            Label {
                objectName: "startRecoveryText"
                visible: card.controller.recoveryPending
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: Theme.textSecondary
                text: qsTr("Reconnect to see whether the last request to %1 ran; other devices wait until then.")
                          .arg(card.controller.recoveryText)
            }
            Button {
                objectName: "startReconnect"
                visible: card.controller.recoveryPending
                highlighted: true
                enabled: !card.controller.linkBusy
                Layout.topMargin: Type.padding
                Layout.bottomMargin: Type.groupSpacing
                text: qsTr("Reconnect")
                onClicked: card.controller.retry()
                Accessible.name: qsTr("Reconnect to %1").arg(card.controller.recoveryText)
                ToolTip.visible: hovered
                ToolTip.delay: 700
                ToolTip.text: qsTr("If %1 will not come back, restarting the program gives the request up.")
                                  .arg(card.controller.recoveryText)
            }
            // The open project's own connection, first: selected when it opened,
            // connected only by a click.
            SectionLabel {
                objectName: "startUsedWith"
                visible: card.usedShown
                text: qsTr("Used with %1").arg(card.project ? card.project.name : "")
            }
            StartRow {
                objectName: "startProjectConnection"
                visible: card.usedShown
                attempted: card.usedShown && card.controller.isLastAttempt(card.projectConnection.method,
                                                                           card.projectConnection.settings)
                caption: card.usedShown
                         ? card.controller.textFor(card.controller.methodById(card.projectConnection.method),
                                                   card.projectConnection.settings)
                         : ""
                detail: ""
                Layout.bottomMargin: card.usedShown ? 10 : 0
                onClicked: activated()
                onActivated: if (card.controller.select(card.projectConnection.method, card.projectConnection.settings))
                    card.controller.connectSelected()
            }
            // Until Reconnect settles it, no other device can be chosen: the
            // choices wait out of sight rather than greyed without a reason.
            SectionLabel {
                visible: card.controller.recentShown.length > 0 && !card.controller.recoveryPending
                text: qsTr("Recent")
            }
            Repeater {
                model: card.controller.recoveryPending ? [] : card.controller.recentShown
                delegate: StartRow {
                    required property var modelData
                    required property int index
                    objectName: "startRecent_" + index
                    attempted: card.controller.isLastAttempt(modelData.method, modelData.settings)
                    caption: card.controller.textFor(card.controller.methodById(modelData.method), modelData.settings)
                    detail: Format.whenText(modelData.time)
                    onClicked: activated()
                    onActivated: if (card.controller.select(modelData.method, modelData.settings))
                        card.controller.connectSelected()
                }
            }
            SectionLabel {
                visible: !card.controller.recoveryPending
                text: qsTr("New connection")
                Layout.topMargin: card.controller.recentShown.length > 0 ? 10 : 0
            }
            Repeater {
                model: card.controller.recoveryPending ? [] : card.controller.methods
                delegate: StartRow {
                    required property var modelData
                    objectName: "startMethod_" + modelData.id
                    // A method with settings of its own is no device by itself.
                    attempted: modelData.settingsForm.toString().length === 0 && card.controller.isLastAttempt(modelData.id, {})
                    caption: modelData.title
                    detail: modelData.description
                    onClicked: activated()
                    onActivated: card.controller.startWith(modelData)
                }
            }
        }
    }
}
