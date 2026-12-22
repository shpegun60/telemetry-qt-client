// What is wrong now, errors first (the designer's spec): at the bottom
// with Transfers and the Log, shown by the status bar's counts or
// Ctrl+Shift+M, never by itself.
// In its own file (DS-2c); host is the window it belongs to.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Telemetry.UX
import TelemetryControls
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    readonly property alias panel: problemsPanel
    uniqueName: "telemetry.problems"
    title: dock.host.problemsModel.count > 0 ? qsTr("%1 %L2").arg(dock.host.views.titleFor("problems")).arg(dock.host.problemsModel.count)
                                         : dock.host.views.titleFor("problems")
    ProblemsPanel {
        id: problemsPanel
        property var kddockwidgets_min_size: Qt.size(300, 120)
        anchors.fill: parent
        problems: dock.host.problemsModel
        fixFor: dock.host.problemFix
        onGoToRequested: function(key) { dock.host.goToProblem(key) }
        onFixRequested: function(key) { dock.host.fixProblem(key) }
    }
}
