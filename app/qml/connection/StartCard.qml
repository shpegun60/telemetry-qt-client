// Disconnected with nothing watched: where to connect, built from Recent and
// the connection methods. A click on a recent entry or on a method without
// settings connects; nothing connects by itself. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TelemetryControls
import "Format.js" as Format

Rectangle {
    id: card
    required property QtObject controller
    required property QtObject session

    objectName: "startCard"
    color: "#11151c"

    // A row of the card; the one clicked says "Connecting…" while the others
    // wait, and stays marked when that attempt failed.
    component StartRow: ListRow {
        id: startRow
        property string key
        property string caption
        property string detail
        readonly property bool started: card.controller.startingKey === key
        text: caption + ", " + detail
        Layout.fillWidth: true
        implicitHeight: 34
        enabled: !card.controller.linkBusy && !card.controller.recoveryPending
        highlighted: started && !card.controller.linkBusy && card.controller.failure.length > 0
        contentItem: RowLayout {
            spacing: 12
            Label {
                text: startRow.caption
                color: startRow.enabled || (startRow.started && card.session.connecting) ? "#e8edf5" : "#6b7a8c"
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Label {
                text: startRow.started && card.session.connecting ? "Connecting…" : startRow.detail
                color: startRow.started && card.session.connecting ? "#a8d4f5" : "#8597ab"
                textFormat: Text.PlainText
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 480)
        spacing: 4
        Label { text: "Connect to a device"; font.pixelSize: 20; font.bold: true; color: "#e8edf5"; Layout.bottomMargin: 8 }
        Label {
            objectName: "startFailure"
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            visible: card.controller.failure.length > 0
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: "#ffb4a8"
            text: "The last attempt failed: " + card.controller.failure
        }
        Label {
            visible: card.controller.recoveryPending
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: "#e0a84a"
            text: card.controller.recoveryExplanation
        }
        ListRow {
            objectName: "startReconnect"
            visible: card.controller.recoveryPending
            // The one way forward: in the accent colour.
            highlighted: true
            enabled: !card.controller.linkBusy
            Layout.fillWidth: true
            implicitHeight: 34
            Layout.bottomMargin: 10
            text: "Reconnect to " + card.controller.recoveryText
            onClicked: activated()
            onActivated: card.controller.retry()
        }
        Label {
            visible: card.controller.recentShown.length > 0
            text: "RECENT"
            color: "#8597ab"
            font.pixelSize: 11
            font.bold: true
        }
        Repeater {
            model: card.controller.recentShown
            delegate: StartRow {
                required property var modelData
                required property int index
                objectName: "startRecent_" + index
                key: "recent:" + index
                caption: card.controller.methodById(modelData.method).title + " · " + modelData.label
                detail: Format.whenText(modelData.time)
                onClicked: activated()
                onActivated: {
                    card.controller.startingKey = key
                    if (card.controller.select(modelData.method, modelData.settings))
                        card.controller.connectSelected()
                }
            }
        }
        Label {
            text: "NEW CONNECTION"
            color: "#8597ab"
            font.pixelSize: 11
            font.bold: true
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
