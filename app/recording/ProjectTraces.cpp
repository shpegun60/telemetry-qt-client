#include "ProjectTraces.hpp"
#include "project/ProjectState.hpp"
#include <QtCore/QFileInfo>
#include <algorithm>

namespace telemetry_client {
ProjectTraces::ProjectTraces(ProjectState* project, HistoryReader* reader, QObject* parent)
    : RecordedTraces(reader, parent), project_(project)
{
    setWholeRuns();
    QObject::connect(this, &RecordedTraces::runsChanged, this, &ProjectTraces::lookAtNewest);
    if (!project) return;
    QObject::connect(project, &ProjectState::stateChanged, this, &ProjectTraces::follow);
    QObject::connect(project, &QObject::destroyed, this, [this] { setFolder({}); });
    follow();
}

void ProjectTraces::follow()
{
    setFolder(project_ && project_->active() ? project_->rootPath() : QString());
}

void ProjectTraces::begun(const QString& file, const QString& run)
{
    const bool follows = !hasDatabase() || showsLiveRun();
    const bool here = hasDatabase() && QFileInfo(databasePath()) == QFileInfo(file);
    setLiveRunId(run);
    newRun_ = !follows && here && run != lastRun_ ? run : QString();
    lastRun_ = run;
    if (follows)
        (void)open(file, run);
    else
        lookAtNewest();
}

void ProjectTraces::lookAtNewest()
{
    const auto listed = runs();
    if (newRun_.isEmpty() || listed.isEmpty())
        return;
    const auto idOf = [](const QVariant& row) { return row.toMap().value(QStringLiteral("runId")).toString(); };
    const auto fresh = std::exchange(newRun_, {});
    const auto before = std::find_if(listed.cbegin(), listed.cend(), [&](const QVariant& row) { return idOf(row) != fresh; });
    if (fresh == liveRunId() && !allRuns() && before != listed.cend() && idOf(run()) == idOf(*before))
        (void)open(databasePath(), fresh);
}

bool ProjectTraces::accepts(const QString& file) const
{
    return projectRecording(file);
}

ProjectTraces::Words ProjectTraces::words() const
{
    return {tr("Open a project to see its recordings."), tr("Choose an existing recording inside the current project."),
            tr("The saved recording %1 is missing from this project."), tr("The saved Trend in this project could not be read."),
            tr("The recording could not be read: %1. Open it again from Project files.")};
}
} // namespace telemetry_client
