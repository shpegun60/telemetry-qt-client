// The Serial method's settings: the port, from those present or typed, and the
// baud rate. The form contract is in ConnectionMethod.hpp. MIT.
import QtQuick
import Telemetry.UX
import QtQuick.Controls
import QtQuick.Layouts
import "../Format.js" as Format

GridLayout {
    id: form
    property var settings: ({})
    property QtObject method: null
    property var recent: []
    signal edited(var settings)
    signal submitted()
    function focusFirst() { port.forceActiveFocus() }

    columns: 2
    columnSpacing: 10
    rowSpacing: 8

    readonly property bool onWindows: Qt.platform.os === "windows"
    readonly property var ports: form.method ? form.method.ports : []
    readonly property bool portsKnown: !!form.method && form.method.portsKnown
    readonly property string typedPort: form.method ? form.method.portName(port.text) : port.text.trim()
    readonly property var chosenPort: form.ports.find(entry => entry.name === form.typedPort) ?? null

    // "Pump 3 was here, 14:20": never that it is, for nobody knows that before a connection; and nothing of a device that
    // did not say who it is. And its name alone, which is shortened where there is no room: the rest of it never is.
    function guestAt(name) {
        const last = form.recent.find(entry => typeof entry.settings?.port === "string" && form.method && form.method.portName(entry.settings.port) === name)
        return last && last.device && last.called ? { note: Format.fill(qsTr("%1 was here, %2"), last.called, Format.whenText(last.time)),
                                                      noteName: Format.nameAlone(last.called, last.device) } : { note: "", noteName: "" }
    }
    // A field tells of an edit before what is bound to its text follows, so
    // both are read from the fields. A port nobody has given yet is left out,
    // so the form opened again still knows that it may offer one.
    function report() {
        const given = { baud: baud.text.length > 0 ? Number(baud.text) : 0 }
        if (!form.mayOffer)
            given.port = form.method ? form.method.portName(port.text) : port.text.trim()
        form.edited(given)
    }
    // The one port on USB is likely the device: put in the empty field once,
    // and never after the user had a say there, in this form or an earlier
    // one: the settings hold a port then, an empty one when it was cleared.
    // Connecting stays the user's.
    property bool mayOffer: false
    function offerLikely() {
        if (!form.mayOffer || form.method.likelyPort.length === 0)
            return
        form.mayOffer = false
        if (port.text.length === 0) {
            port.text = form.method.likelyPort
            form.report()
        }
    }
    function portEdited() {
        form.mayOffer = false
        form.report()
    }
    onPortsChanged: form.offerLikely()
    Component.onCompleted: {
        // Another kind of value, from a hand-edited project, is not shown.
        port.text = typeof form.settings.port === "string" ? form.settings.port : ""
        baud.text = typeof form.settings.baud === "number" ? String(form.settings.baud) : ""
        if (!form.method)
            return
        form.mayOffer = typeof form.settings.port !== "string"
        // In the next turn: whoever listens to edited() has the form only
        // once it is complete.
        Qt.callLater(form.offerLikely)
        form.method.findPorts()
    }
    // A device plugged in, or out, while the form is on screen.
    Timer {
        interval: 2000
        repeat: true
        running: form.visible && !!form.method
        onTriggered: form.method.findPorts()
    }

    Label { text: qsTr("Port"); color: Theme.textSecondary }
    ChoiceField {
        id: port
        objectName: "serialPort"
        Layout.fillWidth: true
        placeholderText: form.onWindows ? qsTr("COM3") : qsTr("/dev/ttyACM0")
        listName: qsTr("Ports on this computer")
        listWidth: Math.max(width, Type.bodyPixels * 32) // room for a description, and for who was there
        noChoices: qsTr("No serial port on this computer")
        // "com6" is COM6 to the list, "ttyACM0" /dev/ttyACM0.
        same: (one, other) => one === (form.method ? form.method.portName(other) : other)
        choices: form.ports.map(entry => Object.assign({ value: entry.name, detail: entry.description }, form.guestAt(entry.name)))
        onListOpening: if (form.method) form.method.findPorts()
        onTextEdited: form.portEdited()
        onPicked: form.portEdited()
        onEditingFinished: text = form.typedPort
        onAccepted: form.submitted()
        Accessible.name: qsTr("Port")
        Accessible.description: portNote.text
    }
    Label {
        id: portNote
        objectName: "serialPortNote"
        Layout.column: 1
        Layout.row: 1
        Layout.fillWidth: true
        // Room for a line even when empty, so the fields below keep their place.
        Layout.minimumHeight: portNoteMetrics.height
        Layout.topMargin: -4
        text: !form.portsKnown ? qsTr("Looking for ports…")
            : form.chosenPort ? [form.guestAt(form.chosenPort.name).note, form.chosenPort.description].filter(each => each.length > 0).join(" · ")
            : form.typedPort.length > 0 ? qsTr("Not on this computer now. Plug the device in, or choose another port.")
            : form.ports.length === 0 ? qsTr("No serial port on this computer. Plug the device in, or type the port's name.")
            : ""
        color: Theme.textMuted
        font.pointSize: Type.caption
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        FontMetrics { id: portNoteMetrics; font: portNote.font }
    }
    Label { text: qsTr("Baud rate"); color: Theme.textSecondary; Layout.column: 0; Layout.row: 2 }
    ChoiceField {
        id: baud
        objectName: "serialBaud"
        Layout.column: 1
        Layout.row: 2
        Layout.preferredWidth: Type.bodyPixels * 9
        listName: qsTr("Usual baud rates")
        inputMethodHints: Qt.ImhDigitsOnly
        validator: RegularExpressionValidator { regularExpression: /[0-9]{0,8}/ }
        choices: ["9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600", "1000000", "2000000"]
                 .map(rate => ({ value: rate, detail: "" }))
        onTextEdited: form.report()
        onPicked: form.report()
        onAccepted: form.submitted()
        Accessible.name: qsTr("Baud rate")
    }
    Label {
        objectName: "serialLine"
        Layout.column: 1
        Layout.row: 3
        Layout.fillWidth: true
        text: qsTr("8 data bits, no parity, 1 stop bit, no flow control")
        color: Theme.textMuted
        font.pointSize: Type.caption
        wrapMode: Text.Wrap
    }
}
