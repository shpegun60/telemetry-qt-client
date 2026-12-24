// The emulated device's settings: the model it serves, its simulated inputs,
// its state, and the requests it served. The window of the emulated-device
// connection method, offered in the Device menu while connected with it. MIT.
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
    height: 720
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
    // One model the device can serve: its name, and beside it what it holds.
    // Choosing it restarts the device, and the client connects again.
    component ModelChoice: RadioButton {
        id: choice
        required property string profile
        required property string summary
        objectName: "emulatedModel_" + profile
        Accessible.description: summary
        Binding on checked { value: settings.device.profile === choice.profile }
        onToggled: if (checked) settings.device.profile = choice.profile
    }
    component ModelSummary: Label {
        id: summaryLabel
        required property ModelChoice choice
        text: choice.summary
        color: Theme.textSecondary
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Accessible.ignored: true
        // The words select their model too.
        TapHandler { onTapped: if (!summaryLabel.choice.checked) summaryLabel.choice.click() }
    }
    // A decimal input that writes on Enter or when it loses focus. 23.5 and
    // 23,5 are one number under any system locale, so no sign can stand for
    // thousands: 1,234.5 is refused, and refused text is named below it.
    component DecimalField: TextField {
        id: field
        required property real value
        required property string name
        property string unit
        // Why the last text was not taken, until the next edit.
        property string refusal
        property bool typed: false
        signal edited(real value)
        function showValue() { text = Qt.binding(() => Number(field.value).toFixed(3)) }
        function take() {
            if (!typed)
                return
            const entry = text.trim()
            const number = Number(entry.replace(",", "."))
            if (/^(\d+[.,]?|\d*[.,]\d{1,3})$/.test(entry) && number <= 1000) {
                typed = false
                field.edited(number)
                showValue()
            } else {
                refusal = entry.length === 0
                    ? qsTr("Not changed: the field was empty · %1 takes 0 to 1000, with up to 3 decimals.").arg(name)
                    : qsTr("Not changed: “%2” · %1 takes 0 to 1000, with up to 3 decimals.").arg(name).arg(entry)
            }
        }
        text: Number(value).toFixed(3)
        inputMethodHints: Qt.ImhFormattedNumbersOnly
        horizontalAlignment: TextInput.AlignRight
        font.family: Type.fixedFamily
        Layout.fillWidth: true
        onTextEdited: {
            typed = true
            refusal = ""
        }
        onEditingFinished: take()
        // Leaving the field shows the device's value again, still bound to it.
        onActiveFocusChanged: if (!activeFocus) {
            take()
            typed = false
            showValue()
        }
        Label {
            anchors.right: parent.right
            anchors.rightMargin: -width - 6
            anchors.verticalCenter: parent.verticalCenter
            text: field.unit
            color: Theme.textSecondary
        }
    }
    component Refusal: Label {
        required property DecimalField field
        visible: text.length > 0
        text: field.refusal
        textFormat: Text.PlainText
        color: Theme.error
        wrapMode: Text.Wrap
        maximumLineCount: 4
        elide: Text.ElideRight
        Layout.columnSpan: 2
        Layout.fillWidth: true
        Accessible.role: Accessible.AlertMessage
    }

    // The whole page scrolls when the window is shorter than its sections;
    // when it is taller, Activity takes the rest.
    Flickable {
        id: page
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.height + 32
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: content
            x: 16
            y: 16
            width: page.width - 32
            height: Math.max(implicitHeight, page.height - 32)
            spacing: 12

            // Which model it serves: the first choice, since it decides the rest.
            Label {
                text: qsTr("Model")
                color: Theme.textPrimary
                font.weight: Type.headingWeight
            }
            GridLayout {
                columns: 2
                columnSpacing: 12
                rowSpacing: 4
                Layout.fillWidth: true
                ModelChoice {
                    id: rich
                    text: qsTr("Rich")
                    profile: "rich"
                    summary: qsTr("The original tree, then power, types, actions, edge and waves · %L1 Fields")
                        .arg(settings.device.fieldCount("rich"))
                }
                ModelSummary { choice: rich }
                ModelChoice {
                    id: basic
                    text: qsTr("Basic")
                    profile: "basic"
                    summary: qsTr("The original tree: measure, device, signals, control and demo · %L1 Fields; the one the checks count")
                        .arg(settings.device.fieldCount("basic"))
                }
                ModelSummary { choice: basic }
                ModelChoice {
                    id: large
                    text: qsTr("Large")
                    profile: "large"
                    summary: qsTr("Rich and scale · %L1 Fields, one of them 6 KiB, for trying the program at scale")
                        .arg(settings.device.fieldCount("large"))
                }
                ModelSummary { choice: large }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pointSize: Type.caption
                color: Theme.textMuted
                text: qsTr("A new model restarts the emulated device; the client connects again and reads its descriptor.")
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.outlineVariant }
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
                    id: voltage
                    objectName: "emulatedVoltage"
                    name: qsTr("Voltage")
                    value: settings.device.voltage
                    unit: qsTr("V")
                    onEdited: function(v) { settings.device.voltage = v }
                }
                Refusal {
                    objectName: "emulatedVoltageRefusal"
                    field: voltage
                }
                Caption { text: qsTr("Current") }
                DecimalField {
                    id: current
                    objectName: "emulatedCurrent"
                    name: qsTr("Current")
                    value: settings.device.current
                    unit: qsTr("A")
                    onEdited: function(v) { settings.device.current = v }
                }
                Refusal {
                    objectName: "emulatedCurrentRefusal"
                    field: current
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
                Layout.minimumHeight: 160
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
}
