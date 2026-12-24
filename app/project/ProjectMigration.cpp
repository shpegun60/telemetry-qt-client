// Converting a project from before the project file, once and safely. MIT.
#include "ProjectMigration.hpp"
#include "ProjectState.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace telemetry_client::migration {
namespace {
constexpr qint64 maxManifestBytes = ProjectState::maxFileBytes;
constexpr QLatin1StringView manifest{".telemetry/project.json"};
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

QString tr(const char* text)
{
    return QCoreApplication::translate("ProjectMigration", text);
}

QString native(const QString& path)
{
    return QDir::toNativeSeparators(path);
}

// Version 1: {"format": "telemetry-project", "version": 1, "state": {...}},
// the state holding an optional display alias, projectName, which the
// project file does not keep: its name is the file's.
bool readManifest(const QString& root, QVariantMap& state, QString& alias, QString& error)
{
    const auto path = ProjectState::checkedPath(root, manifest);
    const QFileInfo info(path);
    const auto refuse = [&](const QString& why) {
        error = tr("Could not convert the older project in %1: %2").arg(native(root), why);
        return false;
    };
    if (path.isEmpty() || !info.isFile() || info.size() <= 0 || info.size() > maxManifestBytes)
        return refuse(tr("a regular .telemetry/project.json of at most %1 MiB is required").arg(maxManifestBytes / (1024 * 1024)));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return refuse(file.errorString());
    const auto bytes = file.read(maxManifestBytes + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > maxManifestBytes)
        return refuse(tr("could not read its bounded project.json"));
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(bytes, &parse);
    const auto object = document.object();
    if (parse.error != QJsonParseError::NoError || !document.isObject() ||
        object.value(QStringLiteral("format")) != QJsonValue(QStringLiteral("telemetry-project")) ||
        !object.value(QStringLiteral("version")).isDouble() ||
        object.value(QStringLiteral("version")).toDouble() != 1.0 ||
        !object.value(QStringLiteral("state")).isObject())
        return refuse(tr("invalid or unsupported project format"));
    auto candidate = object.value(QStringLiteral("state")).toObject().toVariantMap();
    const auto name = candidate.take(QStringLiteral("projectName"));
    alias = name.metaType().id() == QMetaType::QString ? name.toString().trimmed() : QString();
    state = std::move(candidate);
    return true;
}

// A name a file can carry: the characters it cannot hold become '_'.
QString fileNameFrom(const QString& name)
{
    QString result;
    for (const auto character : name) {
        const bool control = character.category() == QChar::Other_Control ||
                             character.category() == QChar::Separator_Line ||
                             character.category() == QChar::Separator_Paragraph;
        result += QStringLiteral("\\/:*?\"<>|").contains(character) || control ? QChar(u'_') : character;
    }
    result = result.left(120).trimmed();
    while (result.endsWith(QChar(u'.')))
        result = result.chopped(1).trimmed();
    return result;
}
} // namespace

QString folderOfManifest(const QString& path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.fileName().compare(QStringLiteral("project.json"), pathCase) != 0)
        return {};
    const QFileInfo state(info.absolutePath());
    if (state.fileName().compare(QStringLiteral(".telemetry"), pathCase) != 0)
        return {};
    return state.absolutePath();
}

bool holdsOlderProject(const QString& folder)
{
    return !folder.isEmpty() && QFileInfo(QDir(folder).filePath(manifest)).isFile();
}

QString olderName(const QString& folder)
{
    const auto root = QFileInfo(folder).canonicalFilePath();
    QVariantMap state;
    QString alias, error;
    if (!root.isEmpty() && readManifest(root, state, alias, error) && !alias.isEmpty())
        return alias;
    return QFileInfo(root.isEmpty() ? folder : root).fileName();
}

QString convertedFileName(const QString& folder)
{
    auto name = fileNameFrom(olderName(folder));
    if (!ProjectState::nameProblem(name).isEmpty())
        name = fileNameFrom(QFileInfo(folder).fileName());
    if (!ProjectState::nameProblem(name).isEmpty())
        name = QStringLiteral("project");
    return name + QLatin1Char('.') + QLatin1String(ProjectState::suffix);
}

QString convert(const QString& root, QString& error)
{
    QVariantMap state;
    QString alias;
    if (!readManifest(root, state, alias, error))
        return {};
    const auto file = ProjectState::checkedPath(root, convertedFileName(root));
    if (file.isEmpty() || QFileInfo::exists(file)) {
        error = tr("Could not convert the older project in %1: its project file cannot be made there.").arg(native(root));
        return {};
    }
    if (!ProjectState::writeFile(root, file, state, error))
        return {};
    // Read back before the manifest goes: the project lives on in the file.
    QVariantMap back;
    QString why;
    if (!ProjectState::readFile(root, file, back, why) || back != state) {
        QFile::remove(file);
        error = tr("Could not convert the older project in %1: the project file read back differs.").arg(native(root));
        return {};
    }
    // If this fails, the next open removes it: the file is the project now.
    finishInterrupted(root);
    return file;
}

void finishInterrupted(const QString& root)
{
    const auto path = ProjectState::checkedPath(root, manifest);
    if (!path.isEmpty() && QFileInfo(path).isFile())
        QFile::remove(path);
}
} // namespace telemetry_client::migration
