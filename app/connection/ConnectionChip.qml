// The connection's state in a word or two, with Retry after a failure; the
// full reason on hover. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import "Format.js" as Format

Rectangle {
    id: chip
    required property QtObject controller
    required property QtObject session
    // While the connection panel is open it names the problem itself.
    property bool panelOpen: false
    signal detailsRequested()
    // What the device is called (TelemetrySession.shownName), and its ID for the eye where
    // that does not tell which one it is (DeviceNaming.sign).
    required property string deviceName
    property string deviceSign: ""
    readonly property bool signed: session.ready && !controller.closing && deviceName.length > 0 && deviceSign.length > 0
    // The state with the device's name in it, and how wide that is, whatever of it there is room for.
    readonly property bool named: session.ready && !controller.closing && deviceName.length > 0
    readonly property string words: controller.closing ? qsTr("Disconnecting…")
        : session.filesOnly ? qsTr("Files only: %1").arg(controller.limitationLabel)
        : session.ready ? (deviceName.length > 0 ? qsTr("Connected · %1").arg(deviceName) : qsTr("Connected"))
        : controller.looking ? qsTr("Looking for %1…").arg(controller.lookingFor)
        : session.connecting ? controller.connectingText
        : controller.recoveryPending ? qsTr("Connection dropped")
        : controller.failure.length > 0 ? qsTr("Not connected: %1").arg(Format.shortError(controller.failure))
        : controller.selectionProblem.length > 0 && !panelOpen ? controller.selectionProblem
        : qsTr("Not connected")
    TextMetrics { id: whole; font: connectionStateLabel.font; text: chip.words }
    // The room that the sign takes. Where the window has less, the word "Connected" gives way first, for the button beside
    // it says Disconnect, and then the name. The sign is never cut: where the name has no more to give, it goes whole; the
    // tip and the title have it. None of them makes a window wider.
    readonly property real signWidth: signed ? Math.ceil(deviceSignLabel.implicitWidth) + Type.padding : 0
    // What it always has: "Pump 3", or why there is no connection with Retry beside it. The same whatever the device is
    // called.
    readonly property real leastWidth: Type.bodyPixels * (session.ready ? 9.5 : 12)
    readonly property real unsignedWidth: Math.ceil(chipRow.implicitWidth) + 20
    readonly property bool signShown: signed && width + 0.5 >= Math.min(leastWidth, unsignedWidth) + signWidth
    readonly property string deviceId: chip.session.deviceId
    // Which one it is, whole, on hover and for screen readers: what it says itself where it is called
    // otherwise here, the unit's ID, which people paste, and where it is.
    readonly property string idText: {
        const lines = []
        if (session.deviceName.length > 0 && session.deviceName !== deviceName)
            lines.push(qsTr("Calls itself %1").arg(session.deviceName))
        if (deviceId.length > 0)
            lines.push(qsTr("ID %1").arg(deviceId))
        const place = controller.activeMethod ? controller.activeMethod.label(controller.activeSettings) : ""
        if (place.length > 0)
            lines.push(place)
        // A serial line may lose one now and then: its value came all the same, and nothing else says so.
        if (session.ready && session.lostAnswers > 0) {
            const last = session.lastLostAnswer.toLocaleTimeString(Qt.locale(), "HH:mm") // untranslated: a format
            lines.push(session.lostAnswers === 1 ? qsTr("1 answer was lost on the line and asked for again, at %1").arg(last)
                : qsTr("%L1 answers were lost on the line and asked for again, the last at %2").arg(session.lostAnswers).arg(last))
        }
        return lines.join("\n")
    }
    Accessible.role: Accessible.StaticText
    Accessible.name: signed ? words + " " + deviceSign : words
    Accessible.description: chip.controller.linkEstablished ? chip.idText : ""

    objectName: "connectionChip"
    implicitWidth: unsignedWidth + signWidth
    implicitHeight: Type.controlHeight
    radius: Type.controlHeight / 2
    // A dropped connection is an error, as the status bar's count says.
    readonly property bool dropped: chip.controller.looking || (chip.controller.recoveryPending && !chip.session.ready && !chip.session.connecting)
    color: chip.session.filesOnly ? Theme.warningContainer : chip.session.ready ? Theme.successContainer : chip.dropped ? Theme.errorContainer
         : controller.failure.length > 0 ? Theme.errorContainer : Theme.neutralContainer
    RowLayout {
        id: chipRow
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - 20 - (chip.signShown ? chip.signWidth : 0)
        spacing: Type.padding
        // Files only carries the warning sign; a dropped connection the error's.
        ToolIcon {
            objectName: "connectionWarning"
            visible: chip.session.filesOnly || chip.dropped
            name: chip.dropped ? "error" : "warning"
            color: chip.dropped ? Theme.error : Theme.warning
            Layout.preferredWidth: Type.iconSize
            Layout.preferredHeight: Type.iconSize
            Accessible.ignored: true
        }
        Label {
            id: connectionStateLabel
            objectName: "connectionState"
            // By the room there is and not by the text that stands there, which would change it.
            readonly property real wanted: Math.min(Math.ceil(whole.advanceWidth) + 1, 420)
            text: chip.named && width + 0.5 < wanted ? chip.deviceName : chip.words
            color: chip.session.filesOnly ? Theme.warning : chip.session.ready ? Theme.success : chip.dropped ? Theme.error
                 : chip.controller.failure.length > 0 ? Theme.error : Theme.textSecondary
            elide: Text.ElideRight
            Layout.fillWidth: true
            Layout.preferredWidth: wanted
            Layout.maximumWidth: wanted
            textFormat: Text.PlainText
        }
        LinkButton {
            objectName: "connectionDetails"
            visible: chip.session.filesOnly
            text: qsTr("Details")
            tint: Theme.warning
            onClicked: chip.detailsRequested()
        }
        LinkButton {
            objectName: "retryLink"
            visible: !chip.controller.linkBusy && !chip.controller.recoveryPending && !chip.controller.looking
                     && chip.controller.failure.length > 0 && chip.controller.lastAttempt.method !== undefined
            text: qsTr("Retry")
            onClicked: chip.controller.retry()
            ToolTip.visible: (hovered || visualFocus) && chip.controller.failure.length > 0
            ToolTip.text: chip.controller.failure
        }
    }
    // Beside the row and not in it: whether it stands there changes nothing of what the chip would like to have.
    Label {
        id: deviceSignLabel
        objectName: "deviceSign"
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        visible: chip.signShown
        text: chip.deviceSign
        font.family: Type.fixedFamily
        color: connectionStateLabel.color
        textFormat: Text.PlainText
        Accessible.ignored: true
    }
    ToolTip.visible: chipArea.containsMouse && (chip.session.filesOnly || controller.failure.length > 0 || controller.recoveryPending
                                                || (chip.session.ready && chip.idText.length > 0))
    ToolTip.text: chip.session.filesOnly ? chip.session.limitationText
                : controller.recoveryPending ? (controller.failure.length > 0
                                                ? controller.failure + "\n" + controller.recoveryExplanation
                                                : controller.recoveryExplanation)
                : controller.failure.length > 0 ? controller.failure : chip.idText
    MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
}
