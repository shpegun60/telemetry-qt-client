// A dock's title bar, loaded by KDDockWidgets through the program's view
// factory (App.cpp): a row high on the title-bar colour, the title in caption
// type, Float and Close as small targets on the right. Every size follows the
// zoom (WINDOW_LAYOUT.md). `floatButton` and `closeButton` are the stock bar's
// names, which the checks press. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import Telemetry.UX
import "qrc:/kddockwidgets/qtquick/views/qml/" as KDDW

KDDW.TitleBarBase {
    id: root
    readonly property QtObject floatButton: floatButton
    readonly property QtObject maximizeButton: maximizeButton
    readonly property QtObject closeButton: closeButton
    // A window floated out of the main window maximises and restores, as any
    // window does (WN-1); a docked bar has no such button. KDDockWidgets' own
    // maximise button would take the float button away from every bar.
    readonly property bool floating: Window.window !== null && !(Window.window instanceof ApplicationWindow)
    readonly property bool maximized: floating && Window.window.visibility === Window.Maximized
    function toggleMaximized() {
        if (!floating)
            return
        if (maximized)
            Window.window.showNormal()
        else
            Window.window.showMaximized()
    }
    heightWhenVisible: Type.controlHeight
    // The focused dock's bar stands out; the others recede to the bars' colour.
    color: root.isFocused ? Theme.surfaceTitleBar : Theme.surfaceBar

    component BarButton: T.AbstractButton {
        id: barButton
        implicitWidth: Type.rowHeight
        implicitHeight: implicitWidth
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        ToolTip.visible: hovered
        ToolTip.delay: 700
        ToolTip.text: text
        Accessible.role: Accessible.Button
        Accessible.name: text
        // Always shown, muted until the pointer is on it.
        readonly property color glyphColor: !enabled ? Theme.textDisabled : hovered ? Theme.textPrimary : Theme.textMuted
        // A 12 px glyph at no zoom.
        readonly property int glyph: Math.round(Type.bodyPixels * 0.9)
        background: Rectangle {
            radius: Type.radius
            color: barButton.down ? Theme.statePressed : barButton.hovered ? Theme.stateHover : "transparent"
        }
    }

    // The focused dock: a bar at the title's left edge besides its colour.
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 2
        color: Theme.accent
        visible: root.isFocused
    }

    Label {
        anchors.left: parent.left
        anchors.leftMargin: Type.padding
        anchors.right: buttons.left
        anchors.rightMargin: Type.spacing
        anchors.verticalCenter: parent.verticalCenter
        text: root.title
        elide: Text.ElideRight
        font.pointSize: Type.caption
        font.weight: Type.headingWeight
        color: root.isFocused ? Theme.textPrimary : Theme.textSecondary
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: Type.tight
        anchors.verticalCenter: parent.verticalCenter
        spacing: Type.spacing
        BarButton {
            id: floatButton
            visible: root.floatButtonVisible
            text: qsTr("Float")
            onClicked: root.floatButtonClicked()
            // Two overlapping windows.
            contentItem: Item {
                readonly property int side: Math.round(floatButton.glyph * 0.75)
                Rectangle {
                    x: Math.round((parent.width - parent.side) / 2) + 2
                    y: Math.round((parent.height - parent.side) / 2) - 2
                    width: parent.side
                    height: parent.side
                    color: "transparent"
                    border.width: 1
                    border.color: floatButton.glyphColor
                }
                Rectangle {
                    x: Math.round((parent.width - parent.side) / 2) - 1
                    y: Math.round((parent.height - parent.side) / 2) + 1
                    width: parent.side
                    height: parent.side
                    color: root.color
                    border.width: 1
                    border.color: floatButton.glyphColor
                }
            }
        }
        BarButton {
            id: maximizeButton
            visible: root.maximizeButtonVisible || root.floating
            text: root.maximizeUsesRestoreIcon || root.maximized ? qsTr("Restore") : qsTr("Maximize")
            onClicked: root.maximizeButtonVisible ? root.maximizeButtonClicked() : root.toggleMaximized()
            // One square to maximise; two offset squares to restore, as every
            // Windows title bar draws them (WN-1).
            contentItem: Item {
                id: maximizeGlyph
                readonly property bool restore: root.maximizeUsesRestoreIcon || root.maximized
                readonly property int side: Math.round(maximizeButton.glyph * (restore ? 0.62 : 0.8))
                readonly property int shift: restore ? Math.max(2, Math.round(side * 0.3)) : 0
                // The front square, whole.
                readonly property int frontX: Math.round((width - side - shift) / 2)
                readonly property int frontY: Math.round((height - side + shift) / 2)
                Rectangle {
                    x: maximizeGlyph.frontX
                    y: maximizeGlyph.frontY
                    width: maximizeGlyph.side
                    height: maximizeGlyph.side
                    color: "transparent"
                    border.width: 1
                    border.color: maximizeButton.glyphColor
                }
                // The square behind it: its top and right edges only.
                Rectangle {
                    visible: maximizeGlyph.restore
                    x: maximizeGlyph.frontX + maximizeGlyph.shift
                    y: maximizeGlyph.frontY - maximizeGlyph.shift
                    width: maximizeGlyph.side
                    height: 1
                    color: maximizeButton.glyphColor
                }
                Rectangle {
                    visible: maximizeGlyph.restore
                    x: maximizeGlyph.frontX + maximizeGlyph.shift + maximizeGlyph.side - 1
                    y: maximizeGlyph.frontY - maximizeGlyph.shift
                    width: 1
                    height: maximizeGlyph.side
                    color: maximizeButton.glyphColor
                }
            }
        }
        BarButton {
            id: closeButton
            enabled: root.closeButtonEnabled
            text: qsTr("Close")
            onClicked: root.closeButtonClicked()
            contentItem: Label {
                text: "×"
                font.pixelSize: Math.round(closeButton.glyph * 1.3)
                color: closeButton.glyphColor
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
