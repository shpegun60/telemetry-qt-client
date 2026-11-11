// The emulated device's settings: its simulated inputs, its state, and the
// requests it served. The window of the emulated-device connection method,
// offered in the Device menu while connected with it. MIT.
import QtQuick
import Telemetry.UX
import QtQuick.Controls
import QtQuick.Layouts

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
    color: Theme.surfaceWindow

    component Value: Label {
        color: Theme.textPrimary
        font.family: Type.fixedFamily
        horizontalAlignment: Text.AlignRight
        Layout.fillWidth: true
    }
    component Caption: Label {
        color: Theme.textSecondary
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
        font.family: Type.fixedFamily
        Layout.fillWidth: true
        onEditingFinished: if (acceptableInput) field.edited(Number(text))
        // Leaving the field shows the device's value again, still bound to it.
        onActiveFocusChanged: if (!activeFocus) text = Qt.binding(() => Number(field.value).toFixed(3))
        Label {
            anchors.right: parent.right
            anchors.rightMargin: -width - 6
            anchors.verticalCenter: parent.verticalCenter
            text: field.unit
            color: Theme.textSecondary
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        // Who the device says it is: its identity file. A client names the
        // device's folder from it when it connects.
        Label {
            text: qsTr("Identity")
            color: Theme.textPrimary
            font.weight: Type.headingWeight
        }
        GridLayout {
            columns: 2
            columnSpacing: 12
            rowSpacing: 8
            Layout.fillWidth: true
            Layout.rightMargin: 24
            Caption { text: qsTr("Name") }
            TextField {
                objectName: "emulatedName"
                Layout.fillWidth: true
                text: settings.device.deviceName
                placeholderText: qsTr("No name")
                maximumLength: 64
                Accessible.name: qsTr("Device name")
                onEditingFinished: settings.device.deviceName = text
                // A name refused by the device shows the one it kept, bound again.
                onActiveFocusChanged: if (!activeFocus) text = Qt.binding(() => settings.device.deviceName)
            }
            Caption { text: qsTr("ID") }
            // Selectable: the ID is what people copy.
            TextEdit {
                objectName: "emulatedId"
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                activeFocusOnTab: true
                color: Theme.textPrimary
                selectionColor: Theme.stateSelected
                selectedTextColor: Theme.selectedForeground
                font.family: Type.fixedFamily
                text: settings.device.deviceId
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Device ID %1").arg(settings.device.deviceId)
            }
            Item { Layout.preferredWidth: 1 }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pointSize: Type.caption
                color: Theme.textMuted
                text: qsTr("A new name takes effect when you connect again.")
            }
        }

        Label {
            text: qsTr("Simulated inputs")
            color: Theme.textPrimary
            font.weight: Type.headingWeight
        }
        GridLayout {
            columns: 2
            columnSpacing: 12
            rowSpacing: 8
            Layout.fillWidth: true
            Layout.rightMargin: 24
            Caption { text: qsTr("Voltage") }
            DecimalField {
                objectName: "emulatedVoltage"
                value: settings.device.voltage
                unit: qsTr("V")
                onEdited: function(v) { settings.device.voltage = v }
            }
            Caption { text: qsTr("Current") }
            DecimalField {
                objectName: "emulatedCurrent"
                value: settings.device.current
                unit: qsTr("A")
                onEdited: function(v) { settings.device.current = v }
            }
        }
        Switch {
            objectName: "emulatedAdvancing"
            text: qsTr("Counter running")
            checked: settings.device.advancing
            onToggled: settings.device.advancing = checked
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.outlineVariant }
        Label {
            text: qsTr("Device state")
            color: Theme.textPrimary
            font.weight: Type.headingWeight
        }
        GridLayout {
            columns: 2
            columnSpacing: 12
            rowSpacing: 4
            Layout.fillWidth: true
            Caption { text: qsTr("Power") }
            Value { objectName: "emulatedPower"; text: qsTr("%1 W").arg(Number(settings.device.power).toFixed(3)) }
            Caption { text: qsTr("Counter") }
            Value { text: String(settings.device.counter) }
            Caption { text: qsTr("Gain") }
            Value { text: Number(settings.device.gain).toFixed(3) }
            Caption { text: qsTr("Enabled") }
            Value { text: settings.device.enabled ? qsTr("yes") : qsTr("no") }
            Caption { text: qsTr("Sample period") }
            Value { text: qsTr("%1 ms").arg(settings.device.samplePeriodMs) }
            Caption { text: qsTr("Writes") }
            Value { text: String(settings.device.writes) }
            Caption { text: qsTr("Commands") }
            Value { text: String(settings.device.commands) }
            Caption { text: qsTr("Services") }
            Value { text: String(settings.device.services) }
            Caption { text: qsTr("Requests served") }
            Value { text: String(settings.device.requests) }
        }
        Button {
            objectName: "emulatedReset"
            text: qsTr("Reset to defaults")
            onClicked: settings.device.resetValues()
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.outlineVariant }
        Label {
            text: qsTr("Activity")
            color: Theme.textPrimary
            font.weight: Type.headingWeight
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
                color: Theme.textSecondary
                font.family: Type.fixedFamily
                font.pointSize: Type.caption
                elide: Text.ElideRight
            }
            ScrollBar.vertical: ScrollBar {}
        }
    }
}
