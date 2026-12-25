// The project is the only implicit storage location; importing is explicit. MIT.
#include "ProjectState.hpp"
#include "recording/Recording.hpp"
#include "ProjectMigration.hpp"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLockFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSysInfo>
#include <QtCore/QThread>

namespace telemetry_client {
namespace {
constexpr int maxNameLength = 120;
constexpr QLatin1StringView stateFolder{".telemetry"};
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

bool within(const QString& root, const QString& path)
{
    const auto relative = QDir(root).relativeFilePath(path);
    return relative != QLatin1String("..") && !relative.startsWith(QLatin1String("../")) &&
           !QDir::isAbsolutePath(relative);
}

QString native(const QString& path)
{
    return QDir::toNativeSeparators(path);
}

QString fileError(const QString& file, const QString& why)
{
    return ProjectState::tr("Could not use the project file %1: %2").arg(native(file), why);
}

bool invisible(QChar character)
{
    return character.category() == QChar::Other_Control || character.category() == QChar::Separator_Line ||
           character.category() == QChar::Separator_Paragraph;
}

// Names Windows keeps for its devices, with or without an extension.
bool reservedOnWindows(const QString& name)
{
    const auto stem = name.section(QChar(u'.'), 0, 0).trimmed().toUpper();
    static const QStringList reserved{QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"),
                                      QStringLiteral("NUL")};
    if (reserved.contains(stem))
        return true;
    return stem.size() == 4 && (stem.startsWith(QLatin1String("COM")) || stem.startsWith(QLatin1String("LPT"))) &&
           stem.at(3) >= QChar(u'1') && stem.at(3) <= QChar(u'9');
}

// A path whose first component is this computer's state, never a document.
bool stateComponent(const QString& relative)
{
    return relative.section(QChar(u'/'), 0, 0).compare(stateFolder, pathCase) == 0;
}

QString severalFiles(const QString& folder, const QStringList& files)
{
    const auto held = files.size() == 2
        ? ProjectState::tr("%1 holds two project files, %2 and %3.").arg(native(folder), files.at(0), files.at(1))
        : ProjectState::tr("%1 holds %2 project files, %3 and %4.")
              .arg(native(folder), QString::number(files.size()), files.mid(0, files.size() - 1).join(QStringLiteral(", ")),
                   files.last());
    return held + QLatin1Char(' ') +
           ProjectState::tr("Open the one you want by its file: choose it in File > Open project, or double-click it.");
}

QString missingFile(const QString& file, const QString& root)
{
    return ProjectState::tr("%1 is no longer in %2, so the project cannot be saved there. If you renamed or moved it, "
                            "close the project and open the file from its new place.")
        .arg(QFileInfo(file).fileName(), native(root));
}
} // namespace

struct ProjectState::Target {
    QString folder; // canonical
    QString file;   // the .tproj in its folder; empty for an older project
    QString name;
    bool older = false;
    // None of the project's own folders beside the file.
    bool alone = false;
    // Other project files beside it: they share its folders, and its lock.
    bool shared = false;
    QString error;
};

ProjectState::ProjectState(QObject* parent) : QObject(parent) {}
ProjectState::~ProjectState() = default;

QString ProjectState::name() const
{
    return active() ? QFileInfo(file_).completeBaseName() : QString();
}
QString ProjectState::documentsRoot() const { return filePath(QStringLiteral("files")); }
QString ProjectState::deviceFilesRoot() const { return filePath(QStringLiteral("devices")); }
QString ProjectState::stateRoot() const { return filePath(stateFolder); }

bool ProjectState::isImportStaging(const QString& name)
{
    static const QRegularExpression staging(QStringLiteral("\\Aimport-.+\\.part(\\.[A-Za-z0-9]{6})?\\z"));
    return staging.match(name).hasMatch();
}

bool ProjectState::isProjectFile(const QString& path)
{
    const QFileInfo info(path);
    return info.suffix().compare(QLatin1String(suffix), Qt::CaseInsensitive) == 0 &&
           !info.completeBaseName().isEmpty();
}

QStringList ProjectState::projectFiles(const QString& folder)
{
    if (folder.isEmpty())
        return {};
    QStringList files;
    const auto names = QDir(folder).entryList({QStringLiteral("*.") + QLatin1String(suffix)},
                                              QDir::Files | QDir::Hidden | QDir::System, QDir::Name);
    for (const auto& name : names) {
        if (isProjectFile(name))
            files.append(name);
    }
    return files;
}

QString ProjectState::projectIn(const QString& folder)
{
    const auto files = projectFiles(folder);
    if (!files.isEmpty())
        return QFileInfo(files.first()).completeBaseName();
    return migration::holdsOlderProject(folder) ? migration::olderName(folder) : QString();
}

QString ProjectState::enclosingProject(const QString& folder)
{
    auto current = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    for (;;) {
        const auto parent = QFileInfo(current).absolutePath();
        if (parent == current)
            return {};
        current = parent;
        if (QFileInfo(current).isDir()) {
            if (const auto name = projectIn(current); !name.isEmpty())
                return name;
        }
    }
}

QString ProjectState::nameProblem(const QString& name)
{
    if (name.trimmed().isEmpty())
        return tr("Enter a name.");
    for (const auto character : name) {
        if (QStringLiteral("\\/:*?\"<>|").contains(character) || invisible(character))
            return tr("Use a name without \\ / : * ? \" < > |.");
    }
    if (name.size() > maxNameLength)
        return tr("Use a name of at most %1 characters.").arg(maxNameLength);
    // Windows drops a trailing dot or space from a file name, and keeps a
    // few names for its devices.
    if (name != name.trimmed() || name.endsWith(QChar(u'.')) || reservedOnWindows(name))
        return tr("Windows cannot use %1 as a file name. Choose another.").arg(name);
    return {};
}

QString ProjectState::renameProblem(const QString& name) const
{
    const auto trimmed = name.trimmed();
    if (const auto problem = nameProblem(trimmed); !problem.isEmpty())
        return problem;
    if (!active())
        return tr("Create or open a project first.");
    const auto target = QDir(root_).filePath(trimmed + QLatin1Char('.') + QLatin1String(suffix));
    if (target.compare(file_, pathCase) != 0 && QFileInfo::exists(target))
        return tr("%1 already holds %2.").arg(native(root_), QFileInfo(target).fileName());
    return {};
}

QString ProjectState::checkedPath(const QString& root, const QString& relative)
{
    if (root.isEmpty() || relative.isEmpty() || relative.contains(QChar(u'\0')))
        return {};
    const QFileInfo rootInfo(root);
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
    // The project file and this computer's state are not documents.
    if (stateComponent(relative) || (!relative.contains(QChar(u'/')) && isProjectFile(relative)))
        return {};
    return relative;
}

bool ProjectState::validState(const QString& root, const QVariantMap& state, QString& error)
{
    const auto object = QJsonObject::fromVariantMap(state);
    if (object.contains(QStringLiteral("openFiles"))) {
        const auto files = object.value(QStringLiteral("openFiles"));
        if (!files.isArray()) {
            error = tr("openFiles must be an array.");
            return false;
        }
        const auto list = files.toArray();
        for (const auto value : list) {
            const auto entry = value.toObject();
            const auto path = entry.value(QStringLiteral("path"));
            if (!value.isObject() || !path.isString() || checkedPath(root, path.toString()).isEmpty()) {
                error = tr("An open file has an invalid project-relative path.");
                return false;
            }
            auto documentPath = path.toString();
            documentPath.replace(QChar(u'\\'), QChar(u'/'));
            if (stateComponent(documentPath) || (!documentPath.contains(QChar(u'/')) && isProjectFile(documentPath))) {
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

bool ProjectState::readFile(const QString& root, const QString& file, QVariantMap& state, QString& error)
{
    const auto path = checkedPath(root, QFileInfo(file).fileName());
    const QFileInfo info(path);
    if (path.isEmpty() || path.compare(QDir::cleanPath(file), pathCase) != 0 || !info.isFile() || info.size() <= 0 ||
        info.size() > maxFileBytes) {
        error = fileError(file, tr("a regular project file of at most %1 MiB is required").arg(maxFileBytes / (1024 * 1024)));
        return false;
    }
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) {
        error = fileError(file, input.errorString());
        return false;
    }
    const auto bytes = input.read(maxFileBytes + 1);
    if (input.error() != QFileDevice::NoError || bytes.size() > maxFileBytes) {
        error = fileError(file, tr("could not read the bounded project file"));
        return false;
    }
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(bytes, &parse);
    const auto object = document.object();
    if (parse.error != QJsonParseError::NoError || !document.isObject() ||
        object.value(QStringLiteral("format")) != QJsonValue(QStringLiteral("telemetry-project")) ||
        !object.value(QStringLiteral("version")).isDouble() ||
        object.value(QStringLiteral("version")).toDouble() != 2.0 ||
        !object.value(QStringLiteral("state")).isObject()) {
        error = fileError(file, tr("invalid or unsupported project format"));
        return false;
    }
    auto candidate = object.value(QStringLiteral("state")).toObject().toVariantMap();
    if (!validState(root, candidate, error)) {
        error = fileError(file, error);
        return false;
    }
    state = std::move(candidate);
    return true;
}

bool ProjectState::writeFile(const QString& root, const QString& file, const QVariantMap& state, QString& error)
{
    if (!validState(root, state, error))
        return false;
    const QJsonObject object{{QStringLiteral("format"), QStringLiteral("telemetry-project")},
                             {QStringLiteral("version"), 2},
                             {QStringLiteral("state"), QJsonObject::fromVariantMap(state)}};
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    const auto path = checkedPath(root, QFileInfo(file).fileName());
    if (bytes.size() > maxFileBytes || path.isEmpty() || path.compare(QDir::cleanPath(file), pathCase) != 0) {
        error = fileError(file, tr("the project state is too large or its path leaves the project"));
        return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit()) {
        error = fileError(file, output.errorString());
        return false;
    }
    return true;
}

ProjectState::Target ProjectState::resolve(const QString& path) const
{
    Target target;
    if (path.trimmed().isEmpty()) {
        target.error = tr("Choose a project file.");
        return target;
    }
    const QFileInfo info(path);
    const auto absolute = QDir::cleanPath(info.absoluteFilePath());
    QString folder;
    if (info.isDir())
        folder = absolute;
    else if (info.isFile() && isProjectFile(absolute))
        folder = QFileInfo(absolute).absolutePath();
    else if (const auto older = migration::folderOfManifest(absolute); !older.isEmpty())
        folder = older;
    else {
        target.error = info.exists() ? tr("%1 is not a Telemetry project file.").arg(native(absolute))
                                     : tr("Could not find %1.").arg(native(absolute));
        return target;
    }
    if (linkedComponent(folder)) {
        target.error = tr("Choose a project without linked path components.");
        return target;
    }
    target.folder = QFileInfo(folder).canonicalFilePath();
    if (target.folder.isEmpty()) {
        target.error = tr("Could not resolve the project folder %1.").arg(native(folder));
        return target;
    }
    const auto files = projectFiles(target.folder);
    target.shared = files.size() > 1;
    // The file named, as the folder spells it; a folder named alone says which only
    // when it holds one.
    auto chosen = files.value(0);
    if (target.shared) {
        chosen.clear();
        if (!info.isDir())
            for (const auto& name : files)
                if (name.compare(info.fileName(), pathCase) == 0)
                    chosen = name;
        if (chosen.isEmpty()) {
            target.error = severalFiles(target.folder, files);
            return target;
        }
    }
    if (!chosen.isEmpty()) {
        target.file = QDir(target.folder).filePath(chosen);
        target.name = QFileInfo(chosen).completeBaseName();
    } else if (migration::holdsOlderProject(target.folder)) {
        target.older = true;
        target.name = migration::olderName(target.folder);
    } else {
        target.error = tr("%1 holds no Telemetry project.").arg(native(target.folder));
        return target;
    }
    target.alone = !target.older;
    for (const auto* child : {".telemetry", "files", "devices", "imports"}) {
        if (QFileInfo(QDir(target.folder).filePath(QLatin1String(child))).isDir())
            target.alone = false;
    }
    return target;
}

QVariantMap ProjectState::olderProject(const QString& path) const
{
    const auto target = resolve(path);
    if (!target.error.isEmpty() || !target.older)
        return {};
    return {{QStringLiteral("name"), target.name},
            {QStringLiteral("fileName"), migration::convertedFileName(target.folder)}};
}

QVariantMap ProjectState::namedPlan(const QString& name, const QString& location, bool newFolder)
{
    const auto trimmed = name.trimmed();
    if (const auto problem = nameProblem(trimmed); !problem.isEmpty())
        return {{QStringLiteral("problem"), problem}};
    const auto place = QDir::fromNativeSeparators(location.trimmed());
    if (place.isEmpty() || !QDir::isAbsolutePath(place))
        return {{QStringLiteral("problem"), tr("Choose a location.")}};
    const auto base = QDir::cleanPath(place);
    const auto folder = newFolder ? QDir(base).filePath(trimmed) : base;
    const auto file = QDir(folder).filePath(trimmed + QLatin1Char('.') + QLatin1String(suffix));
    return {{QStringLiteral("file"), native(file)}, {QStringLiteral("folder"), native(folder)}};
}

QVariantMap ProjectState::plan(const QString& name, const QString& location, bool newFolder, bool unused)
{
    auto result = namedPlan(name, location, newFolder);
    if (result.contains(QStringLiteral("problem")))
        return result;
    const auto base = QDir::cleanPath(QDir::fromNativeSeparators(location.trimmed()));
    const auto folder = newFolder ? QDir(base).filePath(name.trimmed()) : base;
    const auto refuse = [&](const QString& problem, const QString& openable = {}) {
        result.insert(QStringLiteral("problem"), problem);
        if (!openable.isEmpty())
            result.insert(QStringLiteral("openable"), native(openable));
        return result;
    };
    if (linkedComponent(base))
        return refuse(tr("Choose a location without linked path components."));
    if (QFileInfo(base).isDir()) {
        if (const auto held = projectIn(base); !held.isEmpty()) {
            // A project's own folder: no second project in it, nor one in a
            // folder inside it.
            return newFolder ? refuse(tr("This location is inside the project %1. Choose one outside it.").arg(held))
                             : refuse(tr("%1 already holds the project %2. Choose another location.")
                                          .arg(native(base), held), base);
        }
    }
    if (const auto outer = enclosingProject(base); !outer.isEmpty())
        return refuse(tr("This location is inside the project %1. Choose one outside it.").arg(outer));
    if (newFolder && QFileInfo(folder).isDir() && !projectIn(folder).isEmpty())
        return refuse(tr("%1 already holds a project.").arg(native(folder)), folder);
    if (unused && QFileInfo::exists(folder))
        return refuse(tr("%1 already exists. Choose another name or location.").arg(native(folder)));
    if (QFileInfo::exists(folder) && !QFileInfo(folder).isDir())
        return refuse(tr("%1 is a file. Choose another name or location.").arg(native(folder)));
    return result;
}

bool ProjectState::begin()
{
    if (changing_ || QThread::currentThread() != thread())
        return false;
    changing_ = true;
    return true;
}

bool ProjectState::finish(bool success, QString error)
{
    changing_ = false;
    error_ = std::move(error);
    Q_EMIT stateChanged();
    return success;
}

bool ProjectState::lock(const QString& root, const QString& name, bool shared, std::unique_ptr<QLockFile>& held,
                        QString& error) const
{
    if (root == root_)
        return true;
    const auto metadata = checkedPath(root, stateFolder);
    if (metadata.isEmpty() || !QDir().mkpath(metadata)) {
        error = tr("Could not prepare %1 inside project %2.").arg(stateFolder, native(root));
        return false;
    }
    // The extended name: past MAX_PATH, QLockFile deletes its file only by it.
    held = std::make_unique<QLockFile>(extendedLengthPath(QDir(metadata).filePath(QStringLiteral("project.lock"))));
    // A project is held for the whole editing session, not a short update.
    held->setStaleLockTime(0);
    if (held->tryLock(0))
        return true;
    qint64 pid = 0;
    QString host, application;
    if (held->error() == QLockFile::LockFailedError && held->getLockInfo(&pid, &host, &application)) {
        const bool here = host.isEmpty() || host == QSysInfo::machineHostName();
        // The lock is the folder's, and does not say which of its projects is open.
        if (shared)
            error = here ? tr("Another Telemetry Client window has a project in %1 open. Close it there, then open %2 here.")
                               .arg(native(root), name)
                         : tr("A project in %1 is open on %2. Close it there, then open %3 here.").arg(native(root), host, name);
        else
            error = here
            ? tr("%1 is already open in another Telemetry Client window. Switch to that window to work with it.").arg(name)
            : tr("%1 is open on %2. Close it there, then open it here.").arg(name, host);
    } else {
        error = tr("Project %1 could not be locked for writing.").arg(native(root));
    }
    held.reset();
    return false;
}

void ProjectState::publish(const QString& root, const QString& file, QVariantMap state,
                           std::unique_ptr<QLockFile> held, bool alone)
{
    // The new lock was taken first and replaces the old one only here: a
    // refused target never releases the project in use.
    if (held)
        lock_ = std::move(held);
    root_ = root;
    file_ = file;
    state_ = std::move(state);
    alone_ = alone;
    ++generation_;
}

bool ProjectState::create(const QString& file)
{
    if (!begin())
        return false;
    if (file.trimmed().isEmpty() || !isProjectFile(file))
        return finish(false, tr("Choose a .tproj file for the new project."));
    const QFileInfo selected(QDir::cleanPath(QFileInfo(file).absoluteFilePath()));
    const auto name = selected.completeBaseName();
    if (const auto problem = nameProblem(name); !problem.isEmpty())
        return finish(false, problem);
    const auto folder = selected.absolutePath();
    // Check existing ancestors before mkpath: creating through an outside
    // junction must not leave even an empty project directory at its target.
    if (linkedComponent(folder))
        return finish(false, tr("Choose a location without linked path components."));
    if (const auto outer = enclosingProject(folder); !outer.isEmpty())
        return finish(false, tr("This location is inside the project %1. Choose one outside it.").arg(outer));
    if (QFileInfo(folder).isDir() && !projectIn(folder).isEmpty())
        return finish(false, tr("%1 already holds a project.").arg(native(folder)));
    if ((QFileInfo::exists(folder) && !QFileInfo(folder).isDir()) || !QDir().mkpath(folder))
        return finish(false, tr("Could not make the folder %1.").arg(native(folder)));
    const auto root = QFileInfo(folder).canonicalFilePath();
    if (root.isEmpty() || linkedComponent(folder))
        return finish(false, tr("Could not resolve the project folder %1.").arg(native(folder)));
    const auto target = checkedPath(root, selected.fileName());
    if (target.isEmpty())
        return finish(false, tr("The project file would leave its folder."));
    std::unique_ptr<QLockFile> held;
    QString why;
    if (!lock(root, name, false, held, why))
        return finish(false, why);
    // The lock closes the check-to-publication window between cooperating hosts.
    if (!projectIn(root).isEmpty())
        return finish(false, tr("%1 already holds a project.").arg(native(root)));
    for (const auto* child : {"files", "devices", "imports"}) {
        const auto path = checkedPath(root, QLatin1String(child));
        if (path.isEmpty() || !QDir().mkpath(path))
            return finish(false, tr("Could not prepare a folder inside project %1.").arg(native(root)));
    }
    if (!writeFile(root, target, {}, why))
        return finish(false, why);
    publish(root, target, {}, std::move(held), false);
    finish(true);
    Q_EMIT generationChanged();
    return true;
}

bool ProjectState::open(const QString& path)
{
    if (!begin())
        return false;
    auto target = resolve(path);
    if (!target.error.isEmpty())
        return finish(false, target.error);
    const bool alone = target.alone;
    std::unique_ptr<QLockFile> held;
    QString why;
    if (!lock(target.folder, target.name, target.shared, held, why))
        return finish(false, why);
    // Under the lock, again: another writer may have changed the folder.
    target = resolve(target.older ? target.folder : target.file);
    if (!target.error.isEmpty())
        return finish(false, target.error);
    const auto convertedName = target.older ? target.name : QString();
    if (target.older) {
        target.file = migration::convert(target.folder, why);
        if (target.file.isEmpty())
            return finish(false, why);
    } else {
        migration::finishInterrupted(target.folder);
    }
    QVariantMap state;
    if (!readFile(target.folder, target.file, state, why))
        return finish(false, why);
    // Under the lock, so no import of this project is running: a staging copy
    // left by a program that was killed mid-import is never used again.
    const auto leftOver = checkedPath(target.folder, stateFolder);
    if (!leftOver.isEmpty())
        for (const auto& name : QDir(leftOver).entryList({QStringLiteral("import-*")}, QDir::Files | QDir::Hidden))
            if (isImportStaging(name))
                QFile::remove(QDir(leftOver).filePath(name));
    for (const auto* child : {"files", "devices", "imports"}) {
        const auto folder = checkedPath(target.folder, QLatin1String(child));
        if (folder.isEmpty() || !QDir().mkpath(folder))
            return finish(false, tr("Could not prepare a folder inside project %1.").arg(native(target.folder)));
    }
    publish(target.folder, target.file, std::move(state), std::move(held), alone);
    finish(true);
    Q_EMIT generationChanged();
    if (!convertedName.isEmpty())
        Q_EMIT converted(convertedName, file_);
    return true;
}

bool ProjectState::close()
{
    if (!begin())
        return false;
    if (!active())
        return finish(true);
    lock_.reset();
    root_.clear();
    file_.clear();
    state_.clear();
    alone_ = false;
    ++generation_;
    finish(true);
    Q_EMIT generationChanged();
    return true;
}

bool ProjectState::fileMissing() const
{
    return active() && !QFileInfo(file_).isFile();
}

bool ProjectState::saveState(const QVariantMap& state)
{
    if (!begin())
        return false;
    if (!active())
        return finish(false, tr("Create or open a project first."));
    // Saving never makes a vanished file again: the user moved or renamed it,
    // and a second copy here would split the project in two.
    if (!QFileInfo(file_).isFile())
        return finish(false, missingFile(file_, root_));
    QString why;
    if (!writeFile(root_, file_, state, why))
        return finish(false, why);
    state_ = state;
    return finish(true);
}

bool ProjectState::rename(const QString& newName)
{
    if (!begin())
        return false;
    const auto trimmed = newName.trimmed();
    if (const auto problem = renameProblem(trimmed); !problem.isEmpty())
        return finish(false, problem);
    if (trimmed == name())
        return finish(true);
    if (!QFileInfo(file_).isFile())
        return finish(false, missingFile(file_, root_));
    const auto fileName = trimmed + QLatin1Char('.') + QLatin1String(suffix);
    const auto target = checkedPath(root_, fileName);
    QFile current(file_);
    if (target.isEmpty() || !current.rename(target))
        return finish(false, tr("Could not rename %1 to %2: %3")
                                 .arg(QFileInfo(file_).fileName(), fileName, current.errorString()));
    file_ = target;
    return finish(true);
}
} // namespace telemetry_client
