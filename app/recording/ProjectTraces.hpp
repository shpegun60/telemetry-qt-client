// The Trend's recorded runs: the library's RecordedTraces over the open project's
// recordings (TR-2, DQ-1f). MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_TRACES_HPP
#define TELEMETRY_CLIENT_PROJECT_TRACES_HPP
#pragma once
#include "Recording.hpp"
#include <Telemetry/Recording/RecordedTraces.hpp>
#include <QtCore/QPointer>

namespace telemetry_client {
class ProjectState;
using telemetry::ux::RecordedTraces;

// Its folder is the project's while one is open, and its files are the ones the
// program itself records there (projectRecording). What a project keeps of it is
// capture()'s, "recordingView" in project.json.
class ProjectTraces final : public RecordedTraces {
    Q_OBJECT
public:
    explicit ProjectTraces(ProjectState* project, HistoryReader* reader = nullptr, QObject* parent = nullptr);
    // A run has begun in this file. It is shown when nothing is, or the run
    // before it: the one written last, or the newest of the same file, as a
    // project opened again shows it. An earlier run, chosen, stays and so does
    // every run on one axis; the new one is in the run picker. A run that goes on
    // after a break takes no other's place.
    void begun(const QString& file, const QString& run);
    // The run that may go on after a break, or empty, and what the list says of it.
    void awaits(const QString& run, const QString& words) { setOpenRun(run, {}, words); }

protected:
    bool accepts(const QString& file) const override;
    Words words() const override;

private:
    void follow();
    // The same, once the runs of the file are listed.
    void lookAtNewest();
    QPointer<ProjectState> project_;
    QString newRun_; // begun, and not decided yet whether it is shown
    QString lastRun_; // begun last
};
} // namespace telemetry_client
#endif
