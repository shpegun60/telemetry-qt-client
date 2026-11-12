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
        contentItem: RowLayout {
            spacing: Type.groupSpacing
            Label {
                text: startRow.caption
                color: startRow.highlighted ? Theme.selectedForeground
                     : startRow.enabled || startRow.connectingHere ? Theme.textPrimary : Theme.textDisabled
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Label {
                text: startRow.connectingHere ? qsTr("Connecting…") : startRow.detail
                color: startRow.highlighted ? Theme.selectedForeground
                     : startRow.connectingHere ? Theme.info
                     : !startRow.enabled ? Theme.textDisabled : Theme.textMuted
                font.pointSize: Type.caption
                textFormat: Text.PlainText
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 480)
        spacing: Type.tight
        Label {
            text: qsTr("Connect to a device")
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
            visible: card.controller.recoveryPending
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.warning
            text: card.controller.recoveryExplanation
        }
        ListRow {
            objectName: "startReconnect"
            visible: card.controller.recoveryPending
            // The one way forward: in the accent colour.
            highlighted: true
            enabled: !card.controller.linkBusy
            Layout.fillWidth: true
            Layout.bottomMargin: Type.groupSpacing
            text: qsTr("Reconnect to %1").arg(card.controller.recoveryText)
            onClicked: activated()
            onActivated: card.controller.retry()
        }
        SectionLabel {
            visible: card.controller.recentShown.length > 0
            text: qsTr("Recent")
        }
        Repeater {
            model: card.controller.recentShown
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
            text: qsTr("New connection")
            Layout.topMargin: card.controller.recentShown.length > 0 ? 10 : 0
        }
        Repeater {
            model: card.controller.methods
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
