// The TCP method's settings: host and port. Pasting "host:port" into Host fills
// both. Below the form (`below`) where a device of one's own on this computer is,
// for the client sees no difference, and the page that says how to make one
// (EM-2). The form contract is in ConnectionMethod.hpp. MIT.
import QtQuick
import Telemetry.UX
import QtQuick.Controls
import QtQuick.Layouts

GridLayout {
    id: form
    property var settings: ({})
    property QtObject method: null
    signal edited(var settings)
    signal submitted()
    function focusFirst() { host.forceActiveFocus() }

    columns: 2
    columnSpacing: 10
    rowSpacing: 8

    function report() {
        form.edited({ host: host.text.trim(), port: port.text.length > 0 ? Number(port.text) : 0 })
    }

    Label { text: qsTr("Host"); color: Theme.textSecondary }
    TextField {
        id: host
        objectName: "tcpHost"
        Layout.fillWidth: true
        placeholderText: qsTr("192.168.1.10 or a name")
        selectByMouse: true
        // "host:port" (one colon, digits after it) splits into both fields: at
        // once when pasted, when typing only once the field is left, so the
        // port's digits are not split off one by one. An IPv6 address has more
        // than one colon and stays as it is.
        property int lastLength: 0
        function split() {
            const value = text.trim()
            const colon = value.indexOf(":")
            if (colon <= 0 || colon !== value.lastIndexOf(":") || !/^[0-9]{1,5}$/.test(value.substring(colon + 1)))
                return false
            port.text = value.substring(colon + 1)
            text = value.substring(0, colon)
            lastLength = text.length
            form.report()
            return true
        }
        Component.onCompleted: {
            text = form.settings.host || ""
            lastLength = text.length
        }
        onTextEdited: {
            const pasted = text.length - lastLength > 1
            lastLength = text.length
            if (!(pasted && split()))
                form.report()
        }
        onEditingFinished: split()
        onAccepted: {
            split()
            form.submitted()
        }
    }
    Label { text: qsTr("Port"); color: Theme.textSecondary }
    TextField {
        id: port
        objectName: "tcpPort"
        Layout.preferredWidth: 90
        selectByMouse: true
        inputMethodHints: Qt.ImhDigitsOnly
        validator: IntValidator { bottom: 1; top: 65535 }
        Component.onCompleted: text = form.settings.port ? String(form.settings.port) : ""
        onTextEdited: form.report()
        onAccepted: form.submitted()
    }
    readonly property Component below: Component {
        ColumnLayout {
            spacing: 0
            Label {
                objectName: "tcpOwnDevice"
                Layout.fillWidth: true
                text: qsTr("A device of your own can run on this computer too: its host is 127.0.0.1. Several of them have a port each.")
                wrapMode: Text.Wrap
                font.pointSize: Type.caption
                color: Theme.textSecondary
            }
            LinkButton {
                objectName: "tcpOwnDevicePage"
                readonly property string page: "https://github.com/shpegun60/telemetry-ux/blob/main/examples/training_device/README.md"
                // Its words stand under the line's, its frame beside them.
                Layout.leftMargin: -leftPadding
                text: qsTr("How to make one")
                font.pointSize: Type.caption
                Accessible.description: qsTr("Opens a page in the browser.")
                onClicked: Qt.openUrlExternally(page)
                ToolTip.visible: hovered
                ToolTip.delay: 700
                ToolTip.text: qsTr("Opens a page in the browser: a thermostat that runs on this computer, how it is written, and how to build one of your own.")
            }
        }
    }
}
