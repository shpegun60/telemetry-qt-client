// Clear recordings: the open project's recordings, surveyed and removed. MIT.
#include "ProjectRecordings.hpp"
#include "ProjectTraces.hpp"
#include "project/ProjectState.hpp"
#include "Recording.hpp"
#include "WatchRecording.hpp"
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QLockFile>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>

namespace telemetry_client {
namespace {
constexpr qint64 recordingApplicationId = 0x544c5231; // TLR1, RecordingStore's
// What SQLite keeps beside a database while it is open.
const char* const sidecars[] = {"-wal", "-shm", "-journal"};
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
// Whether a database is a recording, and how many runs it holds. Read through
// a connection of its own, closed again before this returns.
struct Inspection {
    bool recording = false;
    qint64 runs = 0;
};
Inspection inspect(const QString& path)
{
    Inspection out;
    const auto name = QStringLiteral("telemetry-recordings-%1").arg(QUuid::createUuid().toString());
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        nameRecordingDatabase(db, path, QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=1000"));
        if (db.open()) {
            QSqlQuery query(db);
            if (query.exec(QStringLiteral("PRAGMA application_id")) && query.next() &&
                query.value(0).toLongLong() == recordingApplicationId) {
                query.finish();
                if (query.exec(QStringLiteral("SELECT count(*) FROM runs")) && query.next()) {
                    out.recording = true;
                    out.runs = query.value(0).toLongLong();
                }
            }
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return out;
}
qint64 bytesOf(const QString& path)
{
    qint64 bytes = QFileInfo(path).size();
    for (const auto* suffix : sidecars) {
        const QFileInfo side(path + QLatin1String(suffix));
        if (side.isFile()) bytes += side.size();
    }
    return bytes;
}
QString sizeText(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}
} // namespace

ProjectRecordings::ProjectRecordings(ProjectState* project, WatchRecording* recording, RecordedTraces* history,
                                     HistoryReader* reader, QObject* parent)
    : QObject(parent), project_(project), recording_(recording), history_(history), reader_(reader)
{
    if (recording) connect(recording, &WatchRecording::changed, this, &ProjectRecordings::changed);
    if (project) connect(project, &ProjectState::stateChanged, this, [this] {
        result_.clear();
        error_.clear();
        Q_EMIT changed();
    });
}

QStringList ProjectRecordings::databases(const QString& projectRoot)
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

QString ProjectRecordings::refusal() const
{
    if (!project_ || !project_->active()) return tr("Open a project to clear its recordings.");
    if (clearing_) return tr("The recordings are being cleared.");
    if (recording_ && recording_->waiting())
        return tr("A recording is about to begin. Stop it first.");
    if (recording_ && recording_->busy())
        return tr("Recording is in progress. Stop it first: clearing never stops a recording.");
    return {};
}

QVariantMap ProjectRecordings::survey() const
{
    const auto root = project_ && project_->active() ? project_->rootPath() : QString();
    qint64 runs = 0, bytes = 0, recordings = 0, others = 0;
    for (const auto paths = databases(root); const auto& path : paths) {
        const auto inspection = inspect(path);
        if (!inspection.recording) { ++others; continue; }
        ++recordings;
        runs += inspection.runs;
        bytes += bytesOf(path);
    }
    return {{QStringLiteral("root"), root},
            {QStringLiteral("runs"), runs},
            {QStringLiteral("recordings"), recordings},
            {QStringLiteral("bytes"), bytes},
            {QStringLiteral("size"), sizeText(bytes)},
            {QStringLiteral("others"), others},
            {QStringLiteral("refusal"), refusal()}};
}

bool ProjectRecordings::clear(const QString& root)
{
    // A run that waits, for its device or for the disk, goes with its file.
    if (recording_ && !recording_->busy()) recording_->letGo();
    error_ = refusal();
    if (error_.isEmpty() && (root.isEmpty() || root != project_->rootPath()))
        error_ = tr("The project changed after it was asked. Ask again.");
    if (!error_.isEmpty()) {
        Q_EMIT changed();
        return false;
    }
    clearing_ = true;
    result_.clear();
    Q_EMIT changed();
    // Trend lets the file go, and the reader closes every connection under
    // this project, before a file is touched.
    if (history_) history_->closeDatabase();
    const QPointer<ProjectRecordings> self(this);
    const auto next = [self, root] { if (self) self->finish(root); };
    if (reader_) reader_->release(root, next);
    else QMetaObject::invokeMethod(this, next, Qt::QueuedConnection);
    return true;
}

// Runs while the reader holds no connection under root and opens none.
void ProjectRecordings::finish(const QString& root)
{
    const auto done = [this](bool complete) {
        clearing_ = false;
        QPointer<ProjectRecordings> alive(this);
        Q_EMIT changed();
        if (alive) Q_EMIT cleared(complete);
    };
    if (!project_ || project_->rootPath() != root) {
        result_ = tr("The project changed before its recordings were cleared. Nothing was removed.");
        done(false);
        return;
    }
    const QDir project(root);
    const auto lastRecording = recording_ ? QFileInfo(recording_->databasePath()).absoluteFilePath() : QString();
    qint64 runs = 0, bytes = 0, removed = 0;
    bool lastRemoved = false;
    QStringList kept;
    for (const auto paths = databases(root); const auto& path : paths) {
        const auto inspection = inspect(path);
        if (!inspection.recording) continue; // not a recording: it stays, as the question said
        const auto shown = QDir::toNativeSeparators(project.relativeFilePath(path));
        // The writer's own lock, under the name it takes it by: held, no
        // recorder can open the file meanwhile; already held, a program is
        // writing it and it stays.
        QLockFile lock(extendedLengthPath(path) + QStringLiteral(".lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(0)) {
            kept.push_back(tr("%1, which another program is writing").arg(shown));
            continue;
        }
        const auto size = bytesOf(path);
        // The database first: if something else holds it open, Windows
        // refuses and nothing of it is touched.
        QFile database(path);
        if (!database.remove()) {
            kept.push_back(tr("%1 (%2)").arg(shown, database.errorString()));
            continue;
        }
        QStringList left;
        for (const auto* suffix : sidecars) {
            QFile side(path + QLatin1String(suffix));
            if (side.exists() && !side.remove()) left.push_back(QFileInfo(side.fileName()).fileName());
        }
        lock.unlock(); // removes the lock file
        if (!left.isEmpty()) kept.push_back(tr("%1 beside it").arg(left.join(QStringLiteral(", "))));
        ++removed;
        runs += inspection.runs;
        bytes += size;
        lastRemoved = lastRemoved || QFileInfo(path).absoluteFilePath().compare(lastRecording, Qt::CaseInsensitive) == 0;
        // Its folders, when nothing else is in them.
        const auto folder = QFileInfo(path).absolutePath();
        if (QDir(folder).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
            QDir().rmdir(folder);
            const auto source = QFileInfo(folder).absolutePath();
            if (QDir(source).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
                QDir().rmdir(source);
        }
    }
    // The Trend's "last recording" counters belonged to a file now gone.
    if (lastRemoved && recording_) recording_->forgetFinished();
    if (!removed && kept.isEmpty())
        result_ = tr("There were no recordings to clear.");
    else if (runs == 1)
        result_ = tr("Cleared 1 run (%1).").arg(sizeText(bytes));
    else
        result_ = tr("Cleared %1 runs (%2).").arg(runs).arg(sizeText(bytes));
    if (!kept.isEmpty()) result_ += u' ' + tr("Kept: %1.").arg(kept.join(QStringLiteral("; ")));
    done(kept.isEmpty());
}
} // namespace telemetry_client
