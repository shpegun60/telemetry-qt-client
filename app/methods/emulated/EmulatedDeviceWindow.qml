// The emulated device's settings: its simulated inputs, its state, and the
// requests it served. The window of the emulated-device connection method,
// offered in the Device menu while connected with it. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: settings
    // The connection method that owns the device (EmulatedDeviceMethod).
    required property QtObject method
    readonly property QtObject device: method.device
    title: method.deviceWindowTitle
    width: 460
    height: 600
    minimumWidth: 360
    minimumHeight: 420
    color: "#11151c"

    component Value: Label {
        color: "#e8edf5"
        font.family: "monospace"
        horizontalAlignment: Text.AlignRight
        Layout.fillWidth: true
    }
    component Caption: Label {
        color: "#9fb0c3"
    }
    // A decimal input that writes on Enter or when it loses focus.
    component DecimalField: TextField {
        id: field
        required property real value
        property string unit
        signal edited(real value)
        text: Number(value).toFixed(3)
        validator: DoubleValidator { bottom: 0; top: 1000; decimals: 3; notation: DoubleValidator.StandardNotation }
        horizontalAlignment: TextInput.AlignRight
        font.family: "monospace"
        Layout.fillWidth: true
        onEditingFinished: if (acceptableInput) field.edited(Number(text))
        onActiveFocusChanged: if (!activeFocus) text = Number(value).toFixed(3)
        Label {
            anchors.right: parent.right
            anchors.rightMargin: -width - 6
            anchors.verticalCenter: parent.verticalCenter
            text: field.unit
            color: "#9fb0c3"
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        Label {
            text: "Simulated inputs"
            color: "#e8edf5"
            font.bold: true
        }
        GridLayout {
            columns: 2
            columnSpacing: 12
            rowSpacing: 8
            Layout.fillWidth: true
            Layout.rightMargin: 24
            Caption { text: "Voltage" }
            DecimalField {
                objectName: "emulatedVoltage"
                value: settings.device.voltage
                unit: "V"
                onEdited: function(v) { settings.device.voltage = v }
            }
            Caption { text: "Current" }
            DecimalField {
                objectName: "emulatedCurrent"
                value: settings.device.current
                unit: "A"
                onEdited: function(v) { settings.device.current = v }
            }
        }
        Switch {
            objectName: "emulatedAdvancing"
            text: "Counter running"
            checked: settings.device.advancing
            onToggled: settings.device.advancing = checked
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#2a3646" }
        Label {
            text: "Device state"
            color: "#e8edf5"
            font.bold: true
        }
        GridLayout {
            columns: 2
            columnSpacing: 12
            rowSpacing: 4
            Layout.fillWidth: true
            Caption { text: "Power" }
            Value { objectName: "emulatedPower"; text: Number(settings.device.power).toFixed(3) + " W" }
            Caption { text: "Counter" }
            Value { text: String(settings.device.counter) }
            Caption { text: "Gain" }
            Value { text: Number(settings.device.gain).toFixed(3) }
            Caption { text: "Enabled" }
            Value { text: settings.device.enabled ? "yes" : "no" }
            Caption { text: "Sample period" }
            Value { text: settings.device.samplePeriodMs + " ms" }
            Caption { text: "Writes" }
            Value { text: String(settings.device.writes) }
            Caption { text: "Commands" }
            Value { text: String(settings.device.commands) }
            Caption { text: "Services" }
            Value { text: String(settings.device.services) }
            Caption { text: "Requests served" }
            Value { text: String(settings.device.requests) }
        }
        Button {
            objectName: "emulatedReset"
            text: "Reset to defaults"
            onClicked: settings.device.resetValues()
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#2a3646" }
        Label {
            text: "Activity"
            color: "#e8edf5"
            font.bold: true
        }
        ListView {
            objectName: "emulatedActivity"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: settings.device.activity
            delegate: Label {
                required property string modelData
                width: ListView.view.width
                text: modelData
                color: "#9fb0c3"
                font.family: "monospace"
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            ScrollBar.vertical: ScrollBar {}
        }
    }
}
