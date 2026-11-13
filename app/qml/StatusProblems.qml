// The status bar's count of Problems: errors, then warnings, each a glyph and
// a number, always there so the target never moves. A glyph takes its
// severity's colour while its count is above zero; at zero both read muted.
// A click shows Problems wherever it is docked. Counts change without motion,
// a toast or a tab switched. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX

AbstractButton {
    id: counts
    objectName: "statusProblems"
    // telemetry::ux::ProblemsModel.
    required property var problems

    readonly property int errors: problems.errorCount
    readonly property int warnings: problems.warningCount
    readonly property string words: errors + warnings === 0 ? qsTr("No problems")
        : qsTr("%1, %2")
            .arg(errors === 1 ? qsTr("1 error") : qsTr("%L1 errors").arg(errors))
            .arg(warnings === 1 ? qsTr("1 warning") : qsTr("%L1 warnings").arg(warnings))

    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    padding: 2
    implicitHeight: Type.rowHeight

    ToolTip.visible: hovered || visualFocus
    ToolTip.text: qsTr("%1. Show Problems").arg(words)
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("%1. Show Problems").arg(words)

    contentItem: RowLayout {
        spacing: 6
        RowLayout {
            spacing: Type.tight
            ToolIcon {
                id: errorGlyph
                objectName: "statusProblemsErrorGlyph"
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                name: "error"
                color: counts.errors > 0 ? Theme.error : Theme.textMuted
            }
            Label {
                objectName: "statusProblemsErrors"
                font.pointSize: Type.caption
                color: counts.errors > 0 ? Theme.textSecondary : Theme.textMuted
                text: qsTr("%L1").arg(counts.errors)
            }
        }
        RowLayout {
            spacing: Type.tight
            ToolIcon {
                objectName: "statusProblemsWarningGlyph"
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                name: "warning"
                color: counts.warnings > 0 ? Theme.warning : Theme.textMuted
            }
            Label {
                objectName: "statusProblemsWarnings"
                font.pointSize: Type.caption
                color: counts.warnings > 0 ? Theme.textSecondary : Theme.textMuted
                text: qsTr("%L1").arg(counts.warnings)
            }
        }
    }
    background: Rectangle {
        radius: 3
        color: counts.down ? Theme.statePressed : counts.hovered ? Theme.stateHover : "transparent"
        border.width: counts.visualFocus ? 2 : 0
        border.color: Theme.focusRing
    }
}
