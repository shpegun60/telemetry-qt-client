// The project is the only implicit storage location; importing is explicit. MIT.
#include "ProjectState.hpp"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLockFile>
#include <QtCore/QSaveFile>
#include <QtCore/QThread>

namespace telemetry_client {
namespace {
constexpr qint64 maxManifestBytes = 1024 * 1024;
const QString metadata = QStringLiteral(".telemetry/project.json");

bool within(const QString& root, const QString& path)
{
    const auto relative = QDir(root).relativeFilePath(path);
    return relative != QLatin1String("..") && !relative.startsWith(QLatin1String("../")) &&
           !QDir::isAbsolutePath(relative);
}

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

QString manifestError(const QString& root, const QString& why)
{
    return ProjectState::tr("Could not use project metadata %1: %2")
        .arg(QDir(root).filePath(metadata), why);
}

bool nameHasControl(const QString& name)
{
    for (const auto character : name) {
        if (character.category() == QChar::Other_Control ||
            character.category() == QChar::Separator_Line ||
            character.category() == QChar::Separator_Paragraph)
            return true;
    }
    return false;
}

bool validName(const QString& name)
{
    return !name.isEmpty() && name.size() <= 120 && name == name.trimmed() && !nameHasControl(name);
}
} // namespace

ProjectState::ProjectState(QObject* parent) : QObject(parent) {}
ProjectState::~ProjectState() = default;

QString ProjectState::name() const
{
    if (!active())
        return {};
    const auto alias = state_.value(QStringLiteral("projectName")).toString();
    return alias.isEmpty() ? QFileInfo(root_).fileName() : alias;
}
QString ProjectState::documentsRoot() const { return filePath(QStringLiteral("files")); }
QString ProjectState::deviceFilesRoot() const { return filePath(QStringLiteral("devices")); }
QString ProjectState::stateRoot() const { return filePath(QStringLiteral(".telemetry")); }

QString ProjectState::checkedPath(const QString& root, const QString& relative)
{
    if (root.isEmpty() || relative.isEmpty() || relative.contains(QChar(u'\0')))
        return {};
    const QFileInfo rootInfo(root);
#ifdef Q_OS_WIN
    constexpr auto pathCase = Qt::CaseInsensitive;
#else
    constexpr auto pathCase = Qt::CaseSensitive;
#endif
    if (!rootInfo.isDir() || linkedComponent(root) || rootInfo.canonicalFilePath().compare(root, pathCase) != 0)
        return {};
    auto normalized = relative;
    normalized.replace(QChar(u'\\'), QChar(u'/'));
    if (QDir::isAbsolutePath(normalized) || normalized.startsWith(QChar(u'/')) ||
        normalized.contains(QChar(u':')))
        return {};
    const auto parts = normalized.split(QChar(u'/'), Qt::KeepEmptyParts);
    auto current = root;
    for (const auto& part : parts) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return {};
        current = QDir(current).filePath(part);
        const QFileInfo info(current);
        if (info.isSymbolicLink() || info.isJunction() || info.isShortcut() || info.isAlias())
            return {};
        if (info.exists() || info.isSymLink()) {
            const auto resolved = info.canonicalFilePath();
            if (resolved.isEmpty() || !within(root, resolved))
                return {};
        }
    }
    return QDir::cleanPath(current);
}

QString ProjectState::filePath(const QString& relative) const
{
    return checkedPath(root_, relative);
}

QString ProjectState::relativePath(const QString& absolute) const
{
    if (!active() || !QDir::isAbsolutePath(absolute))
        return {};
    const auto relative = QDir(root_).relativeFilePath(QDir::cleanPath(absolute));
    if (checkedPath(root_, relative).isEmpty())
        return {};
#ifdef Q_OS_WIN
    constexpr auto pathCase = Qt::CaseInsensitive;
#else
    constexpr auto pathCase = Qt::CaseSensitive;
#endif
    return relative.section(QChar(u'/'), 0, 0).compare(QStringLiteral(".telemetry"), pathCase) == 0
        ? QString() : relative;
}

bool ProjectState::validState(const QString& root, const QVariantMap& state, QString& error)
{
    const auto object = QJsonObject::fromVariantMap(state);
    if (object.contains(QStringLiteral("projectName"))) {
        const auto name = object.value(QStringLiteral("projectName"));
        if (!name.isString() || !validName(name.toString())) {
            error = tr("The project name must contain 1 to 120 characters without control characters.");
            return false;
        }
    }
    if (object.contains(QStringLiteral("openFiles"))) {
        const auto files = object.value(QStringLiteral("openFiles"));
        if (!files.isArray()) {
            error = tr("openFiles must be an array.");
            return false;
        }
        for (const auto value : files.toArray()) {
            const auto entry = value.toObject();
            const auto path = entry.value(QStringLiteral("path"));
            if (!value.isObject() || !path.isString() || checkedPath(root, path.toString()).isEmpty()) {
                error = tr("An open file has an invalid project-relative path.");
                return false;
            }
            auto documentPath = path.toString();
            documentPath.replace(QChar(u'\\'), QChar(u'/'));
#ifdef Q_OS_WIN
            constexpr auto pathCase = Qt::CaseInsensitive;
#else
            constexpr auto pathCase = Qt::CaseSensitive;
#endif
            if (documentPath.section(QChar(u'/'), 0, 0).compare(QStringLiteral(".telemetry"), pathCase) == 0) {
                error = tr("Project metadata cannot be opened as a project document.");
                return false;
            }
            for (const auto* key : {"devicePath", "viewMode"}) {
                const auto field = entry.value(QLatin1String(key));
                if (!field.isUndefined() && !field.isString()) {
                    error = tr("An open file has invalid metadata.");
                    return false;
                }
            }
        }
    }
    return true;
}

bool ProjectState::readState(const QString& root, QVariantMap& state, QString& error)
{
    const auto path = checkedPath(root, metadata);
    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile() || info.size() <= 0 || info.size() > maxManifestBytes) {
        error = manifestError(root, tr("a regular metadata file of at most 1 MiB is required"));
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = manifestError(root, file.errorString());
        return false;
    }
    const auto bytes = file.read(maxManifestBytes + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > maxManifestBytes) {
        error = manifestError(root, tr("could not read the bounded metadata file"));
        return false;
    }
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(bytes, &parse);
    const auto object = document.object();
    if (parse.error != QJsonParseError::NoError || !document.isObject() ||
        object.value(QStringLiteral("format")) != QJsonValue(QStringLiteral("telemetry-project")) ||
        !object.value(QStringLiteral("version")).isDouble() ||
        object.value(QStringLiteral("version")).toDouble() != 1.0 ||
        !object.value(QStringLiteral("state")).isObject()) {
        error = manifestError(root, tr("invalid or unsupported project format"));
        return false;
    }
    auto candidate = object.value(QStringLiteral("state")).toObject().toVariantMap();
    if (!validState(root, candidate, error)) {
        error = manifestError(root, error);
        return false;
    }
    state = std::move(candidate);
    return true;
}

bool ProjectState::writeState(const QString& root, const QVariantMap& state, QString& error)
{
    if (!validState(root, state, error))
        return false;
    const QJsonObject object{{QStringLiteral("format"), QStringLiteral("telemetry-project")},
                             {QStringLiteral("version"), 1},
                             {QStringLiteral("state"), QJsonObject::fromVariantMap(state)}};
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    const auto path = checkedPath(root, metadata);
    if (bytes.size() > maxManifestBytes || path.isEmpty()) {
        error = manifestError(root, tr("metadata is too large or its path escapes the project"));
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        error = manifestError(root, file.errorString());
        return false;
    }
    return true;
}

bool ProjectState::finish(bool success, QString error)
{
    changing_ = false;
    error_ = std::move(error);
    Q_EMIT stateChanged();
    return success;
}

bool ProjectState::activate(const QString& folder, bool creating)
{
    if (changing_ || QThread::currentThread() != thread())
        return false;
    changing_ = true;
    if (folder.isEmpty())
        return finish(false, tr("Choose a project folder."));
    const QFileInfo selected(folder);
    // Check existing ancestors before mkpath: creating through an outside
    // junction must not leave even an empty project directory at its target.
    if (linkedComponent(selected.absoluteFilePath()))
        return finish(false, tr("Choose a project folder without linked path components."));
    if ((!selected.exists() && (!creating || !QDir().mkpath(selected.absoluteFilePath()))) ||
        (selected.exists() && !selected.isDir()))
        return finish(false, tr("Could not open project folder %1.").arg(selected.absoluteFilePath()));
    const auto target = QFileInfo(selected.absoluteFilePath()).canonicalFilePath();
    if (target.isEmpty() || linkedComponent(selected.absoluteFilePath()))
        return finish(false, tr("Could not resolve project folder %1.").arg(folder));
    const auto targetMetadata = checkedPath(target, QStringLiteral(".telemetry"));
    const auto targetManifest = checkedPath(target, metadata);
    if (targetMetadata.isEmpty() || targetManifest.isEmpty())
        return finish(false, tr("The project metadata path leaves its folder."));
    QVariantMap candidate;
    if (creating) {
        if (QFileInfo::exists(targetManifest))
            return finish(false, tr("This folder already contains a Telemetry project. Open it instead."));
    } else {
        QString why;
        if (!readState(target, candidate, why))
            return finish(false, why);
    }
    // Only the lock's containing directory is needed before exclusivity.
    if (!QDir().mkpath(targetMetadata))
        return finish(false, tr("Could not prepare metadata inside project %1.").arg(target));
    std::unique_ptr<QLockFile> targetLock;
    if (target != root_) {
        targetLock = std::make_unique<QLockFile>(QDir(targetMetadata).filePath(QStringLiteral("project.lock")));
        // A project is held for the whole editing session, not a short update.
        targetLock->setStaleLockTime(0);
        if (!targetLock->tryLock(0))
            return finish(false, tr("Project %1 is already open by another writer or cannot be locked.").arg(target));
    }
    QString why;
    // The lock closes the check-to-publication window between cooperating hosts.
    if (creating ? QFileInfo::exists(targetManifest) : !readState(target, candidate, why))
        return finish(false, creating ? tr("This folder already contains a Telemetry project.") : why);
    for (const auto* child : {"files", "devices", "imports"}) {
        const auto path = checkedPath(target, QLatin1String(child));
        if (path.isEmpty() || !QDir().mkpath(path))
            return finish(false, tr("Could not prepare a folder inside project %1.").arg(target));
    }
    if (creating && !writeState(target, candidate, why))
        return finish(false, why);
    if (targetLock)
        lock_ = std::move(targetLock);
    root_ = target;
    state_ = std::move(candidate);
    return finish(true);
}

bool ProjectState::create(const QString& folder) { return activate(folder, true); }
bool ProjectState::open(const QString& folder) { return activate(folder, false); }

bool ProjectState::saveState(const QVariantMap& state)
{
    if (changing_ || QThread::currentThread() != thread())
        return false;
    changing_ = true;
    if (!active())
        return finish(false, tr("Create or open a project first."));
    QString why;
    if (!writeState(root_, state, why))
        return finish(false, why);
    state_ = state;
    return finish(true);
}

bool ProjectState::setName(const QString& name)
{
    if (changing_ || QThread::currentThread() != thread())
        return false;
    const auto trimmed = name.trimmed();
    if (nameHasControl(name) || !validName(trimmed)) {
        changing_ = true;
        return finish(false, tr("The project name must contain 1 to 120 characters without control characters."));
    }
    auto next = state_;
    next.insert(QStringLiteral("projectName"), trimmed);
    return saveState(next);
}

QString ProjectState::importFile(const QString& source)
{
    if (changing_ || QThread::currentThread() != thread())
        return {};
    changing_ = true;
    const QFileInfo original(source);
    if (!active() || !original.isFile() || original.isSymLink()) {
        finish(false, tr("Choose a regular file and open a project before importing it."));
        return {};
    }
    QFile input(original.absoluteFilePath());
    if (!input.open(QIODevice::ReadOnly)) {
        finish(false, tr("Could not import %1: %2").arg(source, input.errorString()));
        return {};
    }
    QString target;
    for (int suffix = 0; suffix < 10000; ++suffix) {
        const auto name = suffix == 0 ? original.fileName()
            : original.completeBaseName() + QStringLiteral("-%1").arg(suffix) +
                (original.suffix().isEmpty() ? QString() : QStringLiteral(".") + original.suffix());
        target = filePath(QStringLiteral("imports/") + name);
        if (target.isEmpty() || !QFileInfo::exists(target))
            break;
        target.clear();
    }
    if (target.isEmpty()) {
        finish(false, tr("Could not choose a safe, unused import filename."));
        return {};
    }
    QSaveFile output(target);
    if (!output.open(QIODevice::WriteOnly)) {
        finish(false, tr("Could not import %1: %2").arg(source, output.errorString()));
        return {};
    }
    for (;;) {
        const auto block = input.read(64 * 1024);
        if (block.isEmpty()) {
            if (input.error() != QFileDevice::NoError) {
                finish(false, tr("Could not read imported file %1: %2").arg(source, input.errorString()));
                return {};
            }
            break;
        }
        if (output.write(block) != block.size()) {
            finish(false, tr("Could not write imported file %1: %2").arg(target, output.errorString()));
            return {};
        }
    }
    if (!output.commit()) {
        finish(false, tr("Could not publish imported file %1: %2").arg(target, output.errorString()));
        return {};
    }
    finish(true);
    return target;
}
} // namespace telemetry_client
