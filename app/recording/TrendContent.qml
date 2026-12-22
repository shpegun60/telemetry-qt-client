import QtQuick
import QtQuick.Controls
import Telemetry.UX

// The Trend dock's content: the program's recorded runs and its recording.
HistoryContent {
    history: recordedTraces
    recorder: watchRecording
    projectOpen: project.active
    // A run opened with no values chosen shows the live Plot's, if recorded.
    Binding {
        target: recordedTraces
        property: "preferredPaths"
        value: device.plot.traces ? device.plot.traces.plotted : []
    }
}
