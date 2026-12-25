// Save project as: the worker copies; only queued progress reaches the GUI. MIT.
#include "ProjectCopy.hpp"
#include "ProjectState.hpp"

#include <QtConcurrent/QtConcurrentRun>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QFutureWatcher>
#include <QtCore/QDateTime>
#include <QtCore/QIODevice>
#include <QtCore/QLocale>
#include <QtCore/QStorageInfo>
#include <QtCore/QThread>
#include <algorithm>
#include <atomic>
#include <exception>
#include <utility>
#include <vector>
#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#else
#include <cerrno>
#include <unistd.h>
#endif

namespace telemetry_client {
namespace {
constexpr qint64 chunkBytes = 64 * 1024;
// A large file goes to the disk in parts of this size, so that Cancel never waits for
// gigabytes that the system took faster than the disk does.
constexpr qint64 flushBytes = 64 * 1024 * 1024;
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

QString native(const QString& path)
{
    return QDir::toNativeSeparators(path);
}

// devices/<source>/recordings/ and everything in it.
bool recording(const QString& relative)
{
    const auto parts = relative.split(QLatin1Char('/'));
    return parts.size() >= 3 && parts.at(0).compare(QLatin1String("devices"), pathCase) == 0 &&
           parts.at(2).compare(QLatin1String("recordings"), pathCase) == 0;
}

// What a copy never takes: the project's own file (the copy's is written last),
// locks, SQLite's shared-memory index (rebuilt on open) and import staging.
bool leftOut(const QString& relative, const QString& projectFile)
{
    const auto name = relative.section(QLatin1Char('/'), -1);
    const auto folder = relative.section(QLatin1Char('/'), 0, -2);
    return relative.compare(projectFile, pathCase) == 0 || name.endsWith(QLatin1String(".lock"), Qt::CaseInsensitive) ||
           name.endsWith(QLatin1String("-shm"), Qt::CaseInsensitive) ||
           (folder.compare(QLatin1String(".telemetry"), pathCase) == 0 && ProjectState::isImportStaging(name));
}

struct Listing {
    QStringList folders;
    std::vector<std::pair<QString, qint64>> files;
    qint64 bytes = 0, recordingBytes = 0;
    bool cancelled = false;
};

// The project's folders and files that a copy takes, each checked inside the
// project: a link or a junction is never followed.
Listing list(const QString& root, const QString& projectFile, bool leaveRecordingsOut,
             const std::function<bool()>& cancelled)
{
    Listing listing;
    QDirIterator entries(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System | QDir::NoSymLinks,
                         QDirIterator::Subdirectories);
    while (entries.hasNext()) {
        if (cancelled && cancelled()) {
            listing.cancelled = true;
            return listing;
        }
        const auto path = entries.next();
        const auto info = entries.fileInfo();
        const auto relative = QDir(root).relativeFilePath(path);
        if (info.isSymbolicLink() || info.isJunction() || ProjectState::checkedPath(root, relative).isEmpty())
            continue;
        if (leaveRecordingsOut && recording(relative))
            continue;
        if (info.isDir()) {
            listing.folders.append(relative);
        } else if (info.isFile() && !leftOut(relative, projectFile)) {
            listing.files.emplace_back(relative, info.size());
            listing.bytes += info.size();
            if (recording(relative))
                listing.recordingBytes += info.size();
        }
    }
    // Parents before their children.
    std::sort(listing.folders.begin(), listing.folders.end());
    return listing;
}

// The drive a path is on, or would be on: its nearest existing folder's.
QStorageInfo storageFor(const QString& path)
{
    auto current = QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path)).absoluteFilePath());
    while (!QFileInfo::exists(current)) {
        const auto parent = QFileInfo(current).absolutePath();
        if (parent == current)
            break;
        current = parent;
    }
    return QStorageInfo(current);
}

// The system's own flush. Qt has none for a QFile; QSaveFile does it when it commits.
bool flushToDisk(QFile& file, QString& why)
{
    if (!file.flush()) {
        why = file.errorString();
        return false;
    }
#ifdef Q_OS_WIN
    if (FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(file.handle()))))
        return true;
    const auto error = GetLastError();
    // A file system that has no such thing: what it was given, it has.
    if (error == ERROR_INVALID_FUNCTION || error == ERROR_NOT_SUPPORTED)
        return true;
    why = qt_error_string(int(error));
#else
    int result = 0;
    do {
        result = fsync(file.handle());
    } while (result != 0 && errno == EINTR);
    if (result == 0 || errno == EINVAL || errno == ENOTSUP)
        return true;
    why = qt_error_string(errno);
#endif
    return false;
}

QString volumeName(const QStorageInfo& storage)
{
    auto root = native(storage.rootPath());
    while (root.size() > 1 && (root.endsWith(QLatin1Char('\\')) || root.endsWith(QLatin1Char('/'))))
        root.chop(1);
    return root;
}
} // namespace

BlockCopy copyBlocks(QIODevice& input, QIODevice& output, qint64 size, const std::function<bool()>& cancelled,
                     const std::function<void(qint64)>& copied, QString& why)
{
    qint64 done = 0;
    while (done < size) {
        if (cancelled())
            return BlockCopy::Cancelled;
        const auto block = input.read((std::min)(chunkBytes, size - done));
        if (block.isEmpty()) {
            why = input.errorString();
            return BlockCopy::Read;
        }
        if (output.write(block) != block.size()) {
            why = output.errorString();
            return BlockCopy::Write;
        }
        done += block.size();
        copied(done);
    }
    return BlockCopy::Done;
}

struct ProjectCopy::Job {
    QString source, projectFile, name, folder, file;
    QVariantMap state;
    bool leaveRecordingsOut = false;
    Flush flush;
    std::atomic<bool> cancelled{false}, progressQueued{false};
    std::atomic<qint64> copied{0}, total{0};
};

struct ProjectCopy::Result {
    QString file, error;
    bool cancelled = false;
};

ProjectCopy::ProjectCopy(ProjectState* project, QObject* parent, Flush flush)
    : QObject(parent), project_(project), flush_(flush ? std::move(flush) : Flush(flushToDisk))
{
}

ProjectCopy::~ProjectCopy()
{
    if (job_)
        job_->cancelled.store(true, std::memory_order_relaxed);
    // No thread or callback outlives the owner: cancellation waits for the
    // block being copied, then the worker removes what it made.
    if (worker_.joinable())
        worker_.join();
}

QString ProjectCopy::sizeText(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

QVariantMap ProjectCopy::space(const QString& location)
{
    const auto storage = storageFor(location);
    return {{QStringLiteral("volume"), volumeName(storage)},
            {QStringLiteral("free"), storage.isValid() ? storage.bytesAvailable() : qint64(-1)}};
}

void ProjectCopy::measure()
{
    if (!project_ || !project_->active())
        return;
    const auto root = project_->rootPath();
    const auto file = QFileInfo(project_->file()).fileName();
    const auto asked = ++measuring_;
    projectBytes_ = recordingBytes_ = -1;
    Q_EMIT measured();
    auto* watcher = new QFutureWatcher<std::pair<qint64, qint64>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, asked] {
        watcher->deleteLater();
        if (asked != measuring_)
            return;
        std::tie(projectBytes_, recordingBytes_) = watcher->result();
        Q_EMIT measured();
    });
    watcher->setFuture(QtConcurrent::run([root, file] {
        const auto listing = list(root, file, false, {});
        return std::pair<qint64, qint64>(listing.bytes, listing.recordingBytes);
    }));
}

bool ProjectCopy::refuse(QString error)
{
    error_ = std::move(error);
    Q_EMIT stateChanged();
    return false;
}

bool ProjectCopy::start(const QString& file, const QVariantMap& state, bool leaveRecordingsOut)
{
    if (QThread::currentThread() != thread() || active_)
        return false;
    if (!project_ || !project_->active())
        return refuse(tr("Open a project first."));
    const QFileInfo target(QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(file)).absoluteFilePath()));
    if (!ProjectState::isProjectFile(target.filePath()) || !ProjectState::nameProblem(target.completeBaseName()).isEmpty())
        return refuse(tr("Choose a name for the copy."));
    if (QFileInfo::exists(target.absolutePath()))
        return refuse(tr("%1 already exists. Choose another name or location.").arg(native(target.absolutePath())));
    auto job = std::make_shared<Job>();
    job->source = project_->rootPath();
    job->projectFile = QFileInfo(project_->file()).fileName();
    job->name = project_->name();
    job->folder = target.absolutePath();
    job->file = target.fileName();
    job->state = state;
    if (leaveRecordingsOut)
        job->state.remove(QStringLiteral("recordingView"));
    job->leaveRecordingsOut = leaveRecordingsOut;
    job->flush = flush_;
    active_ = true;
    cancelling_ = false;
    copied_ = total_ = 0;
    error_.clear();
    job_ = job;
    try {
        worker_ = std::thread([this, job] {
            const auto result = run(job, [this, job] {
                // At most one queued update, however busy the GUI is.
                if (job->progressQueued.exchange(true, std::memory_order_acq_rel))
                    return;
                QMetaObject::invokeMethod(this, [this, job] {
                    job->progressQueued.store(false, std::memory_order_release);
                    if (job_ != job || !active_)
                        return;
                    copied_ = job->copied.load(std::memory_order_relaxed);
                    total_ = job->total.load(std::memory_order_relaxed);
                    Q_EMIT stateChanged();
                }, Qt::QueuedConnection);
            });
            QMetaObject::invokeMethod(this, [this, job, result] { complete(job, result); }, Qt::QueuedConnection);
        });
    } catch (const std::exception& exception) {
        job_.reset();
        active_ = false;
        return refuse(tr("Could not start the copy: %1").arg(QString::fromLocal8Bit(exception.what())));
    }
    Q_EMIT stateChanged();
    return true;
}

void ProjectCopy::cancel()
{
    if (QThread::currentThread() != thread() || !job_ || cancelling_)
        return;
    job_->cancelled.store(true, std::memory_order_relaxed);
    cancelling_ = true;
    Q_EMIT stateChanged();
}

ProjectCopy::Result ProjectCopy::run(const std::shared_ptr<Job>& job, const std::function<void()>& progress)
{
    const auto cancelled = [&] { return job->cancelled.load(std::memory_order_relaxed); };
    // Everything this copy makes, so a stop removes exactly that.
    std::vector<QString> madeFolders, madeFiles;
    const auto undo = [&] {
        for (auto it = madeFiles.rbegin(); it != madeFiles.rend(); ++it)
            QFile::remove(*it);
        for (auto it = madeFolders.rbegin(); it != madeFolders.rend(); ++it)
            QDir().rmdir(*it);
    };
    const auto stopped = [&](const QString& relative, const QString& verb, const QString& why) {
        undo();
        return Result{{}, tr("The copy stopped: %1 could not be %2: %3. Nothing was left in %4; %5 is unchanged.")
                              .arg(native(relative), verb, why, native(job->folder), job->name)};
    };
    const auto cancelledResult = [&] {
        undo();
        return Result{{}, {}, true};
    };
    const auto listing = list(job->source, job->projectFile, job->leaveRecordingsOut, cancelled);
    if (listing.cancelled)
        return cancelledResult();
    job->total.store(listing.bytes, std::memory_order_relaxed);
    progress();
    const auto storage = storageFor(job->folder);
    if (storage.isValid() && storage.bytesAvailable() < listing.bytes)
        return {{}, tr("%1 has %2 free; the copy needs %3. Leave recordings out, or choose another drive.")
                        .arg(volumeName(storage), sizeText(storage.bytesAvailable()), sizeText(listing.bytes))};
    // The new folder and any missing folders above it.
    QStringList missing;
    for (auto current = job->folder; !QFileInfo::exists(current);) {
        missing.prepend(current);
        const auto parent = QFileInfo(current).absolutePath();
        if (parent == current)
            break;
        current = parent;
    }
    if (missing.isEmpty() || missing.last() != job->folder)
        return {{}, tr("%1 already exists. Choose another name or location.").arg(native(job->folder))};
    for (const auto& folder : std::as_const(missing)) {
        if (!QDir().mkdir(folder))
            return stopped(folder, tr("made"), tr("the folder could not be created"));
        madeFolders.push_back(folder);
    }
    const auto root = QFileInfo(job->folder).canonicalFilePath();
    if (root.isEmpty())
        return stopped(job->folder, tr("made"), tr("the folder could not be resolved"));
    for (const auto& relative : listing.folders) {
        if (cancelled())
            return cancelledResult();
        const auto path = QDir(root).filePath(relative);
        if (!QDir().mkdir(path))
            return stopped(relative, tr("written"), tr("the folder could not be created"));
        madeFolders.push_back(path);
    }
    qint64 before = 0;
    for (const auto& [relative, size] : listing.files) {
        if (cancelled())
            return cancelledResult();
        QFile input(QDir(job->source).filePath(relative));
        if (!input.open(QIODevice::ReadOnly))
            return stopped(relative, tr("read"), input.errorString());
        const auto path = QDir(root).filePath(relative);
        QFile output(path);
        if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return stopped(relative, tr("written"), output.errorString());
        madeFiles.push_back(path);
        QString why;
        const auto written = input.fileTime(QFileDevice::FileModificationTime);
        auto moved = BlockCopy::Done;
        qint64 done = 0;
        do {
            const auto part = (std::min)(flushBytes, size - done);
            moved = copyBlocks(input, output, part, cancelled, [&](qint64 copied) {
                job->copied.store(before + done + copied, std::memory_order_relaxed);
                progress();
            }, why);
            done += part;
            // The time goes with the bytes; a file system that keeps none costs the copy nothing.
            if (moved == BlockCopy::Done && done == size && output.flush() && written.isValid())
                output.setFileTime(written, QFileDevice::FileModificationTime);
            if (moved == BlockCopy::Done && !job->flush(output, why))
                moved = BlockCopy::Write;
        } while (moved == BlockCopy::Done && done < size);
        // Closed before anything is removed: Windows keeps an open file.
        if (moved != BlockCopy::Done) {
            input.close();
            output.close();
        }
        if (moved == BlockCopy::Cancelled)
            return cancelledResult();
        if (moved == BlockCopy::Read)
            return stopped(relative, tr("read"), why);
        if (moved == BlockCopy::Write)
            return stopped(relative, tr("written"), why);
        output.close();
        if (output.error() != QFileDevice::NoError)
            return stopped(relative, tr("written"), output.errorString());
        before += size;
    }
    if (cancelled())
        return cancelledResult();
    // The project file last: a copy without it is not a project.
    const auto file = QDir(root).filePath(job->file);
    QString why;
    if (!ProjectState::writeFile(root, file, job->state, why))
        return stopped(job->file, tr("written"), why);
    return {file, {}};
}

void ProjectCopy::complete(const std::shared_ptr<Job>& job, const Result& result)
{
    if (job_ != job)
        return;
    if (worker_.joinable())
        worker_.join();
    job_.reset();
    active_ = false;
    cancelling_ = false;
    error_ = result.error;
    const QPointer<ProjectCopy> alive(this);
    Q_EMIT stateChanged();
    if (!alive)
        return;
    Q_EMIT finished(result.file, result.error, result.cancelled);
}
} // namespace telemetry_client
