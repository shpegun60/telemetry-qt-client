#include "ProjectTraces.hpp"
#include "project/ProjectState.hpp"

namespace telemetry_client {
ProjectTraces::ProjectTraces(ProjectState* project, HistoryReader* reader, QObject* parent)
    : RecordedTraces(reader, parent), project_(project)
{
    if (!project) return;
    QObject::connect(project, &ProjectState::stateChanged, this, &ProjectTraces::follow);
    QObject::connect(project, &QObject::destroyed, this, [this] { setFolder({}); });
    follow();
}

void ProjectTraces::follow()
{
    setFolder(project_ && project_->active() ? project_->rootPath() : QString());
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
