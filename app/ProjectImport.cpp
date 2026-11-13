// The worker owns its file handles; only queued progress reaches the GUI. MIT.
#include "ProjectImport.hpp"
#include "ProjectState.hpp"

#include <QtCore/QDir>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <atomic>
#include <algorithm>
#include <exception>
#include <functional>

namespace telemetry_client {
namespace {
constexpr qint64 chunkBytes = 64 * 1024;
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

bool linkedComponent(const QString& path)
{
    auto current = QFileInfo(path).absoluteFilePath();
    for (;;) {
        const QFileInfo info(current);
        if (info.isSymbolicLink() || info.isJunction() || info.isShortcut() || info.isAlias())
            return true;
        const auto parent = info.absolutePath();
        if (parent == current)
            return false;
        current = parent;
    }
}

QString checkedPath(const QString& root, const QString& relative)
{
    const QFileInfo rootInfo(root);
    if (root.isEmpty() || !rootInfo.isDir() || linkedComponent(root) ||
        rootInfo.canonicalFilePath().compare(root, pathCase) != 0 || relative.isEmpty() ||
        relative.contains(QChar(u'\0')) || relative.contains(QChar(u':')))
        return {};
    auto normalized = relative;
    normalized.replace(QChar(u'\\'), QChar(u'/'));
    if (QDir::isAbsolutePath(normalized) || normalized.startsWith(QChar(u'/')))
        return {};
    auto current = root;
    for (const auto& part : normalized.split(QChar(u'/'), Qt::KeepEmptyParts)) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return {};
        current = QDir(current).filePath(part);
        const QFileInfo info(current);
        if (info.isSymbolicLink() || info.isJunction() || info.isShortcut() || info.isAlias())
            return {};
        if (info.exists()) {
            const auto canonical = info.canonicalFilePath();
            const auto resolved = QDir(root).relativeFilePath(canonical);
            if (canonical.isEmpty() || QDir::isAbsolutePath(resolved) || resolved == QLatin1String("..") ||
                resolved.startsWith(QLatin1String("../")))
                return {};
        }
    }
    return current;
}

QString importName(const QFileInfo& source, int suffix)
{
    return suffix == 0 ? source.fileName()
        : source.completeBaseName() + QStringLiteral("-%1").arg(suffix) +
              (source.suffix().isEmpty() ? QString() : QStringLiteral(".") + source.suffix());
}
} // namespace

struct ProjectImport::Job {
    QString root, source;
    qint64 size = 0;
    std::atomic<bool> cancelled{false}, progressQueued{false};
    std::atomic<qint64> copied{0};
};

struct ProjectImport::Result {
    QString local, error;
};

ProjectImport::ProjectImport(ProjectState* project, QObject* parent) : QObject(parent), project_(project) {}

ProjectImport::~ProjectImport()
{
    if (job_)
        job_->cancelled.store(true, std::memory_order_relaxed);
    // No detached thread or QObject callback can outlive the owner. Cancellation
    // waits for the current filesystem read, not a GUI event or native session.
    if (worker_.joinable())
        worker_.join();
}

bool ProjectImport::refuse(QString error)
{
    error_ = std::move(error);
    progress_ = 0;
    Q_EMIT stateChanged();
    return false;
}

bool ProjectImport::start(const QString& source)
{
    if (QThread::currentThread() != thread() || active_ || publishing_)
        return false;
    if (!project_ || !project_->active())
        return refuse(tr("Create or open a project before importing a file."));
    const QFileInfo original(source);
    if (!original.isFile() || linkedComponent(original.absoluteFilePath()))
        return refuse(tr("Choose a regular file without linked path components."));
    const auto root = project_->rootPath();
    if (checkedPath(root, QStringLiteral("imports/") + original.fileName()).isEmpty() ||
        checkedPath(root, QStringLiteral(".telemetry")).isEmpty())
        return refuse(tr("The import destination is unavailable or leaves the project."));
    auto job = std::make_shared<Job>();
    job->root = root;
    job->source = original.absoluteFilePath();
    job->size = original.size();
    active_ = true;
    progress_ = 0;
    error_.clear();
    job_ = job;
    try {
        worker_ = std::thread([this, job] {
            const auto result = copy(job, [this, job] {
                // Coalesce progress: at most one queued event, even if the GUI
                // is busy while a very large file is copied.
                if (job->progressQueued.exchange(true, std::memory_order_acq_rel))
                    return;
                QMetaObject::invokeMethod(this, [this, job] {
                    job->progressQueued.store(false, std::memory_order_release);
                    if (job_ != job || !active_)
                        return;
                    progress_ = job->size > 0 ? double(job->copied.load(std::memory_order_relaxed)) / double(job->size) : 0;
                    Q_EMIT stateChanged();
                }, Qt::QueuedConnection);
            });
            QMetaObject::invokeMethod(this, [this, job, result] { complete(job, result); }, Qt::QueuedConnection);
        });
    } catch (const std::exception& exception) {
        job_.reset();
        active_ = false;
        return refuse(tr("Could not start the import worker: %1").arg(QString::fromLocal8Bit(exception.what())));
    }
    Q_EMIT stateChanged();
    return true;
}

void ProjectImport::cancel()
{
    if (QThread::currentThread() == thread() && job_)
        job_->cancelled.store(true, std::memory_order_relaxed);
}

ProjectImport::Result ProjectImport::copy(const std::shared_ptr<Job>& job, const std::function<void()>& progress)
{
    const auto cancelled = [&] { return job->cancelled.load(std::memory_order_relaxed); };
    const auto cancelledResult = [] { return Result{{}, tr("Import cancelled.")}; };
    if (cancelled())
        return cancelledResult();
    const QFileInfo before(job->source);
    if (!before.isFile() || linkedComponent(job->source) || before.size() != job->size)
        return {{}, tr("The source file changed or became unavailable before import.")};
    const auto imports = checkedPath(job->root, QStringLiteral("imports"));
    const auto stagingRelative = QStringLiteral(".telemetry/import-") +
        QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".part");
    const auto staging = checkedPath(job->root, stagingRelative);
    if (imports.isEmpty() || staging.isEmpty() || !QDir().mkpath(imports))
        return {{}, tr("Could not prepare an import inside the project.")};
    // Remove only this job's published staging file. QSaveFile itself removes
    // its uncommitted temporary file, also in this project directory.
    struct Cleanup {
        QString root, relative, path;
        ~Cleanup() { if (checkedPath(root, relative) == path) QFile::remove(path); }
    } cleanup{job->root, stagingRelative, staging};
    QFile input(job->source);
    if (!input.open(QIODevice::ReadOnly))
        return {{}, tr("Could not read %1: %2").arg(job->source, input.errorString())};
    if (input.size() != job->size || linkedComponent(job->source) || checkedPath(job->root, stagingRelative) != staging)
        return {{}, tr("The source or destination changed before import.")};
    QSaveFile output(staging);
    output.setDirectWriteFallback(false);
    if (!output.open(QIODevice::WriteOnly))
        return {{}, tr("Could not create an import in the project: %1").arg(output.errorString())};
    qint64 copied = 0;
    while (copied < job->size) {
        if (cancelled())
            return cancelledResult();
        const auto block = input.read((std::min)(chunkBytes, job->size - copied));
        if (block.isEmpty())
            return {{}, tr("Could not read all of %1: %2").arg(job->source, input.errorString())};
        if (output.write(block) != block.size())
            return {{}, tr("Could not write imported bytes: %1").arg(output.errorString())};
        copied += block.size();
        job->copied.store(copied, std::memory_order_relaxed);
        progress();
    }
    if (!input.read(1).isEmpty() || input.error() != QFileDevice::NoError ||
        QFileInfo(job->source).lastModified() != before.lastModified())
        return {{}, tr("The source file changed while it was imported.")};
    if (cancelled())
        return cancelledResult();
    if (checkedPath(job->root, stagingRelative) != staging || !output.commit())
        return {{}, tr("Could not finish the imported copy: %1").arg(output.errorString())};
    for (int suffix = 0; suffix < 10000; ++suffix) {
        if (cancelled())
            return cancelledResult();
        const auto target = checkedPath(job->root, QStringLiteral("imports/") + importName(before, suffix));
        if (target.isEmpty() || checkedPath(job->root, stagingRelative) != staging)
            return {{}, tr("The import destination changed or leaves the project.")};
        if (QFileInfo::exists(target))
            continue;
        // QFile::rename refuses an existing destination. The staging and final
        // files are on the project's same filesystem; no copy overwrites a file.
        if (QFile::rename(staging, target))
            return {target, {}};
        if (!QFileInfo::exists(target))
            return {{}, tr("Could not publish imported file %1.").arg(target)};
    }
    return {{}, tr("Could not choose an unused import filename.")};
}

void ProjectImport::complete(const std::shared_ptr<Job>& job, const Result& result)
{
    if (job_ != job)
        return;
    if (worker_.joinable())
        worker_.join();
    job_.reset();
    active_ = false;
    progress_ = result.local.isEmpty() ? progress_ : 1;
    error_ = result.error;
    publishing_ = true;
    const QPointer<ProjectImport> alive(this);
    Q_EMIT stateChanged();
    if (!alive)
        return;
    publishing_ = false;
    Q_EMIT finished(result.local, result.error);
}
} // namespace telemetry_client
