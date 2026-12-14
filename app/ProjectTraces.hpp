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

protected:
    bool accepts(const QString& file) const override;
    Words words() const override;

private:
    void follow();
    QPointer<ProjectState> project_;
};
} // namespace telemetry_client
#endif
