// The Viewer dock (DS-2c): its own file; the window it belongs to is host.
// The opened files, one tab each: made on the first Open, a tab beside the
// Plots, where a table has room. The tabs are the library's; writing to the
// device, the questions about copies and where a row leads are the window's.
// The keys that act on the tabs stay in the window, Main.qml: declared here
// they would follow the dock into a window of its own when it floats.
import QtQuick
import Telemetry
import Telemetry.UX
import com.kdab.dockwidgets 2.0 as KDDW

KDDW.DockWidget {
    id: dock
    required property var host
    // Writes a tab's copy to the device, or says why it can't be written now.
    required property WriteToDevice writer
    readonly property alias tabs: fileTabs
    uniqueName: "telemetry.viewer"
    title: dock.host.views.titleFor("viewer")
    Rectangle {
        property var kddockwidgets_min_size: Qt.size(360, 240)
        anchors.fill: parent
        color: Theme.surfaceWindow
        TelemetryFilesTabs {
            id: fileTabs
            anchors.fill: parent
            files: dock.host.files
            // The list is a dock of its own, open or not; a file's actions are on the window's toolbar and in its tab's menu.
            listShown: false
            toolsShown: false
            // The window's own from everywhere; in a window of its own that has none of them they are the tabs'.
            takesTabKeys: dock.isFloating
            questionsShown: false
            writeBlocked: dock.writer.blocked(current)
            onWriteRequested: dock.writer.ask(current)
            onEndpointRequested: (path, place) => dock.host.showEndpoint(path, place)
            onProgramRequested: localFile => dock.host.showOwnProgram(localFile)
        }
    }
    // The dock comes forward with this file's tab, and the keyboard goes where the file is.
    function showFile(localFile) {
        fileTabs.show(localFile)
        dock.host.showDock(dock)
        // Once more in the dock's window, which may have been made just now.
        Qt.callLater(function() { fileTabs.show(localFile) })
    }
}
