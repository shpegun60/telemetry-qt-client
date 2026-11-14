// Disconnected with nothing watched: where to connect, built from Recent and
// the connection methods. A click on a recent entry or on a method without
// settings connects; nothing connects by itself. MIT.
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

    objectName: "startCard"
    color: Theme.surfaceWindow

    // A section label: sentence case, the caption step, medium weight.
    component SectionLabel: Label {
        color: Theme.textSecondary
        font.pointSize: Type.caption
        font.weight: Type.headingWeight
    }

    // A row of the card; the one clicked says "Connecting…" while the others
    // wait, and stays marked when that attempt failed. A marked row draws all
    // its text in the selected foreground.
    component StartRow: ListRow {
        id: startRow
        property string key
        property string caption
        property string detail
        readonly property bool started: card.controller.startingKey === key
        readonly property bool connectingHere: started && card.session.connecting
        text: qsTr("%2, %1").arg(detail).arg(caption)
        Layout.fillWidth: true
        enabled: !card.controller.linkBusy && !card.controller.recoveryPending
        highlighted: started && !card.controller.linkBusy && card.controller.failure.length > 0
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
                text: startRow.connectingHere ? qsTr("Connecting…") : startRow.detail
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
                visible: (startRow.hovered || startRow.visualFocus) && startRow.enabled && !startRow.connectingHere
                text: qsTr("Connect ›")
                color: startRow.highlighted ? Theme.selectedForeground : Theme.textSecondary
                font.pointSize: Type.caption
                Accessible.ignored: true
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 480)
        spacing: Type.tight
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
                key: "recent:" + index
                caption: qsTr("%1 · %2").arg(card.controller.methodById(modelData.method).title).arg(modelData.label)
                detail: Format.whenText(modelData.time)
                onClicked: activated()
                onActivated: {
                    card.controller.startingKey = key
                    if (card.controller.select(modelData.method, modelData.settings))
                        card.controller.connectSelected()
                }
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
                key: "method:" + modelData.id
                caption: modelData.title
                detail: modelData.description
                onClicked: activated()
                onActivated: {
                    card.controller.startingKey = key
                    card.controller.startWith(modelData)
                }
            }
        }
    }
}
