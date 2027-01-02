#include "ProjectTraces.hpp"
#include "project/ProjectState.hpp"
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSet>
#include <algorithm>

namespace telemetry_client {
ProjectTraces::ProjectTraces(ProjectState* project, HistoryReader* reader, QObject* parent)
    : RecordedTraces(reader, parent), project_(project), reader_(reader)
{
    setWholeRuns();
    // Another file is shown: the one before it lies beside it now.
    QObject::connect(this, &RecordedTraces::changed, this, &ProjectTraces::besideAnother);
    QObject::connect(this, &RecordedTraces::runsChanged, this, &ProjectTraces::lookAtNewest);
    if (!project) return;
    QObject::connect(project, &ProjectState::stateChanged, this, &ProjectTraces::follow);
    QObject::connect(project, &QObject::destroyed, this, [this] { setFolder({}); });
    follow();
}

void ProjectTraces::follow()
{
    const auto before = folder();
    setFolder(project_ && project_->active() ? project_->rootPath() : QString());
    if (folder() == before) return;
    besides_.clear();
    wanted_.clear();
    looked_ = false;
    setBeside({});
}

namespace {
// A source or file name the recorder writes: the reader's rule.
bool token(const QString& text)
{
    if (text.isEmpty() || text.size() > 80) return false;
    for (const auto c : text)
        if (!(c >= u'a' && c <= u'z') && !(c >= u'A' && c <= u'Z') &&
            !(c >= u'0' && c <= u'9') && c != u'_' && c != u'-') return false;
    return true;
}
bool linked(const QFileInfo& file)
{
    return file.isSymbolicLink() || file.isJunction() || file.isShortcut() || file.isAlias();
}
QString stampOf(const QString& file)
{
    QString out;
    for (const auto* suffix : {"", "-wal"})
        if (const QFileInfo info(file + QLatin1String(suffix)); info.isFile())
            out += QStringLiteral("%1:%2 ").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
    return out;
}
} // namespace

QStringList ProjectTraces::databases(const QString& projectRoot)
{
    QStringList found;
    if (projectRoot.isEmpty()) return found;
    const QDir devices(QDir(projectRoot).filePath(QStringLiteral("devices")));
    const auto sources = devices.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
    for (const auto& source : sources) {
        if (!token(source.fileName()) || linked(source)) continue;
        const QFileInfo folder(QDir(source.absoluteFilePath()).filePath(QStringLiteral("recordings")));
        if (!folder.isDir() || linked(folder)) continue;
        const auto files = QDir(folder.absoluteFilePath()).entryInfoList(QDir::Files | QDir::Hidden, QDir::Name);
        for (const auto& file : files) {
            const auto name = file.fileName();
            if (!name.endsWith(u".sqlite") || !token(name.chopped(7)) || linked(file)) continue;
            found.push_back(file.absoluteFilePath());
        }
    }
    return found;
}

void ProjectTraces::lookBeside()
{
    looked_ = true;
    if (!reader_ || folder().isEmpty()) return setBeside({});
    const QDir root(folder());
    std::vector<std::pair<QDateTime, QString>> files;
    for (const auto paths = databases(folder()); const auto& path : paths)
        files.emplace_back(std::max(QFileInfo(path).lastModified(), QFileInfo(path + QStringLiteral("-wal")).lastModified()), root.relativeFilePath(path));
    std::sort(files.begin(), files.end(), [](const auto& one, const auto& other) { return one.first > other.first; });
    all_ = qsizetype(files.size());
    if (files.size() > besideMost) files.resize(besideMost);
    QSet<QString> there;
    wanted_.clear();
    for (const auto& [time, file] : files) {
        there.insert(file);
        if (const auto known = besides_.constFind(file); known == besides_.cend() || known->stamp != stampOf(root.filePath(file)))
            wanted_ << file;
    }
    besides_.removeIf([&there](const auto& each) { return !there.contains(each.key()); });
    readBeside();
}

void ProjectTraces::readBeside()
{
    if (reading_) return;
    if (wanted_.isEmpty()) return sayBeside();
    HistoryRequest request;
    request.mode = HistoryRequest::Mode::Catalog;
    request.folder = folder();
    request.file = wanted_.takeFirst();
    request.maximumSeries = 1;
    request.once = true;
    const auto stamp = stampOf(QDir(request.folder).filePath(request.file));
    const auto took = [this, folder = request.folder, file = request.file, stamp](HistoryResult result) {
        reading_ = false;
        // Another project meanwhile, or its files are taken away.
        if (folder != this->folder()) return lookAround();
        // Another program held it for a moment, or it is damaged: it is looked at again when the list opens the next time.
        if (result.cancelled || !result.error.isEmpty()) {
            besides_.remove(file);
            return readBeside();
        }
        Beside beside{stamp, {}};
        if (!result.runs.isEmpty()) {
            const auto& newest = result.runs.first();
            QSet<QString> runs;
            qint64 end = newest.utcMs;
            for (const auto& run : std::as_const(result.runs)) {
                runs.insert(run.runId);
                if (run.runId == newest.runId && run.hasSamples)
                    end = std::max(end, run.utcMs + (run.lastSampleNs - run.monotonicOriginNs) / 1'000'000);
            }
            beside.run = {{QStringLiteral("key"), file}, {QStringLiteral("device"), newest.sourceId}, {QStringLiteral("runs"), int(runs.size())},
                          {QStringLiteral("runId"), newest.runId}, {QStringLiteral("open"), newest.state == QStringLiteral("open")},
                          {QStringLiteral("elsewhere"), newest.state == QStringLiteral("open") && result.writer == telemetry::recording::HistoryWriter::Another},
                          {QStringLiteral("startUtcMs"), newest.utcMs}, {QStringLiteral("endUtcMs"), end}};
        }
        besides_.insert(file, beside);
        readBeside();
    };
    reading_ = reader_->submit(&lane_, request, took) != 0;
    if (!reading_) wanted_.clear();
}

void ProjectTraces::besideAnother()
{
    if (shown_ != (hasDatabase() ? databasePath() : QString())) sayBeside();
}

void ProjectTraces::sayBeside()
{
    shown_ = hasDatabase() ? databasePath() : QString();
    const auto open = shown_.isEmpty() ? QString() : QDir(folder()).relativeFilePath(shown_);
    QVariantList rows;
    for (auto each = besides_.cbegin(); each != besides_.cend(); ++each)
        if (!each->run.isEmpty() && each.key() != open)
            rows << each->run;
    // In one order, whatever the table's is.
    std::sort(rows.begin(), rows.end(), [](const QVariant& one, const QVariant& other) {
        const auto at = [](const QVariant& row) { return std::pair(-row.toMap().value(QStringLiteral("startUtcMs")).toLongLong(), row.toMap().value(QStringLiteral("key")).toString()); };
        return at(one) < at(other);
    });
    setBeside(rows, all_ > besideMost ? tr("The %L1 newest of %L2 recordings").arg(besideMost).arg(all_) : QString());
}

void ProjectTraces::begun(const QString& file, const QString& run)
{
    const bool follows = !hasDatabase() || showsLiveRun();
    const bool here = hasDatabase() && QFileInfo(databasePath()) == QFileInfo(file);
    setLiveRunId(run);
    newRun_ = !follows && here && run != lastRun_ ? run : QString();
    lastRun_ = run;
    lookAround();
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
