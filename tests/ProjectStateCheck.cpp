// QtCore-only project ownership, refusal and metadata publication checks. MIT.
#include "ProjectState.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <cstdio>

namespace {
unsigned checks = 0, failures = 0;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::fprintf(stderr, "Project check %u failed: %s\n", checks, message);
    }
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool write(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QString marker(const QString& root) { return QDir(root).filePath(QStringLiteral(".telemetry/project.json")); }
QVariantMap withFile(const QString& path)
{
    return {{QStringLiteral("openFiles"), QVariantList{QVariantMap{
        {QStringLiteral("path"), path}, {QStringLiteral("devicePath"), QStringLiteral("config/settings.bin")},
        {QStringLiteral("viewMode"), QStringLiteral("hex")}}}}};
}
bool directoryLink(const QString& target, const QString& link)
{
#ifdef Q_OS_WIN
    // Fixture-only NTFS junction, no privilege requirement. No path is removed
    // through a second shell; QDir::rmdir below removes only the junction itself.
    const auto paths = target + link;
    if (paths.contains(QChar(u'"')) || paths.contains(QChar(u'%')) ||
        paths.contains(QChar(u'\r')) || paths.contains(QChar(u'\n')))
        return false;
    QProcess process;
    process.setProgram(QStringLiteral("cmd.exe"));
    process.setNativeArguments(QStringLiteral("/d /c mklink /J \"") + QDir::toNativeSeparators(link) +
        QStringLiteral("\" \"") + QDir::toNativeSeparators(target) + QChar(u'"'));
    process.start();
    return process.waitForFinished(10000) && process.exitCode() == 0 && QFileInfo(link).isJunction();
#else
    return QFile::link(target, link) && QFileInfo(link).isSymbolicLink();
#endif
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir fixture;
    if (!fixture.isValid())
        return 2;
    const auto a = fixture.filePath(QStringLiteral("A"));
    const auto b = fixture.filePath(QStringLiteral("B"));
    const auto bad = fixture.filePath(QStringLiteral("bad"));
    telemetry_client::ProjectState first;
    check(!first.active() && first.rootPath().isEmpty() && first.documentsRoot().isEmpty() &&
          first.deviceFilesRoot().isEmpty() && first.stateRoot().isEmpty(), "inactive creates no storage paths");
    check(!first.saveState({}) && !first.error().isEmpty(), "cannot save before choosing project");
    check(!first.open(a) && !QFileInfo::exists(a), "opening missing project creates nothing");
    check(first.create(a) && first.active() && first.name() == QLatin1String("A") && first.error().isEmpty(),
          "new project becomes active");
    const auto canonicalA = QFileInfo(a).canonicalFilePath();
    check(first.rootPath() == canonicalA && QFileInfo(first.documentsRoot()).isDir() &&
          QFileInfo(first.deviceFilesRoot()).isDir() && QFileInfo(first.stateRoot()).isDir(),
          "all normal storage directories are under project");
    const auto initial = QJsonDocument::fromJson(read(marker(a))).object();
    check(initial.value(QStringLiteral("format")) == QJsonValue(QStringLiteral("telemetry-project")) &&
          initial.value(QStringLiteral("version")).toInt() == 1 && initial.value(QStringLiteral("state")).isObject(),
          "versioned marker is published");
    check(QFileInfo::exists(first.filePath(QStringLiteral(".telemetry/project.lock"))), "session lock lives in project");
    check(first.relativePath(first.filePath(QStringLiteral("files/a.bin"))) == QLatin1String("files/a.bin") &&
          first.relativePath(fixture.filePath(QStringLiteral("outside.bin"))).isEmpty() &&
          first.relativePath(first.filePath(QStringLiteral(".telemetry/project.json"))).isEmpty() &&
          first.relativePath(QStringLiteral("files/a.bin")).isEmpty(),
          "saved document paths are project-relative and exclude internal metadata");
    const auto goodState = withFile(QStringLiteral("files/not-downloaded-yet.bin"));
    check(first.saveState(goodState) && first.state() == goodState, "valid relative document metadata saved");
    const auto saved = read(marker(a));
    for (const auto& path : {QStringLiteral("/outside.bin"), QStringLiteral("C:/outside.bin"),
             QStringLiteral("../outside.bin"), QStringLiteral("files/../../outside.bin"),
             QStringLiteral("files\\..\\outside.bin"), QStringLiteral("files//name.bin"),
             QStringLiteral("files/./name.bin"), QStringLiteral("files/name.bin:stream")}) {
        check(first.filePath(path).isEmpty(), "unsafe relative lookup refused");
        check(!first.saveState(withFile(path)) && first.state() == goodState && read(marker(a)) == saved,
              "unsafe document path leaves state and marker intact");
    }
    check(!first.saveState({{QStringLiteral("openFiles"), QStringLiteral("not an array")}}) &&
          read(marker(a)) == saved, "wrong openFiles shape refused atomically");
    check(!first.saveState({{QStringLiteral("openFiles"), QVariantList{QVariantMap{}}}}) &&
          read(marker(a)) == saved, "missing document path refused atomically");
    check(!first.saveState(withFile(QStringLiteral(".telemetry/project.json"))) && read(marker(a)) == saved,
          "internal project marker cannot be restored as an editable document");
    check(!first.saveState({{QStringLiteral("large"), QString(1024 * 1024 + 1, QChar(u'x'))}}) &&
          first.state() == goodState && read(marker(a)) == saved, "oversized save keeps previous bytes");

    telemetry_client::ProjectState second;
    check(QDir().rmdir(first.filePath(QStringLiteral("imports"))), "remove an unused ordinary directory while owner holds lock");
    check(!second.open(a) && !second.active() && !second.error().isEmpty(), "another writer cannot open locked project");
    check(!QFileInfo::exists(first.filePath(QStringLiteral("imports"))),
          "refused second writer does not recreate ordinary project directories");
    check(!second.create(a) && !second.active() && read(marker(a)) == saved, "create cannot overwrite existing project");
    check(first.open(a) && first.state() == goodState, "owner can reopen its own locked project");
    check(first.create(b) && first.name() == QLatin1String("B"), "new project switches only on success");
    check(second.open(a) && second.state() == goodState, "switch releases previous project lock");
    check(QDir().mkpath(QDir(bad).filePath(QStringLiteral(".telemetry"))), "prepare malformed fixture");
    check(write(marker(bad), QByteArray("{broken")), "write malformed fixture");
    check(!second.open(bad) && second.rootPath() == canonicalA && second.state() == goodState,
          "malformed target leaves previous active project");
    for (const auto& bytes : {QByteArray("[]"), QByteArray("{\"format\":\"other\",\"version\":1,\"state\":{}}"),
             QByteArray("{\"format\":\"telemetry-project\",\"version\":2,\"state\":{}}"),
             QByteArray("{\"format\":\"telemetry-project\",\"version\":true,\"state\":{}}"),
             QByteArray("{\"format\":\"telemetry-project\",\"version\":1,\"state\":{\"openFiles\":[{\"path\":\"../evil\"}]}}")}) {
        check(write(marker(bad), bytes) && !second.open(bad) && second.rootPath() == canonicalA,
              "unsupported or escaping marker refused before publication");
    }
    check(write(marker(bad), QByteArray(1024 * 1024 + 1, 'x')) && !second.open(bad) &&
          second.rootPath() == canonicalA, "oversized input refused before publication");

    const auto backup = QDir(a).filePath(QStringLiteral(".telemetry/previous.json"));
    check(QFile::rename(marker(a), backup) && QDir().mkpath(marker(a)), "prepare deterministic metadata write refusal");
    check(!second.saveState({{QStringLiteral("changed"), true}}) && second.state() == goodState,
          "failed QSaveFile does not publish in-memory state");
    check(QDir().rmdir(marker(a)) && QFile::rename(backup, marker(a)) && read(marker(a)) == saved,
          "previous durable marker remains available after write failure");

    const auto source = fixture.filePath(QStringLiteral("settings.bin"));
    const QByteArray payload("\0one\xfftwo", 8);
    check(write(source, payload), "prepare binary import");
    const auto imported = second.importFile(source);
    check(imported == second.filePath(QStringLiteral("imports/settings.bin")) && read(imported) == payload &&
          read(source) == payload, "explicit import copies exact bytes inside project");
    const auto duplicate = second.importFile(source);
    check(duplicate == second.filePath(QStringLiteral("imports/settings-1.bin")) && read(duplicate) == payload &&
          read(imported) == payload, "second import never overwrites earlier copy");
    check(second.importFile(fixture.path()).isEmpty() && !second.error().isEmpty(), "directory import refused");
    const auto outside = fixture.filePath(QStringLiteral("outside"));
    check(QDir().mkpath(outside), "prepare outside directory");
    const auto link = QDir(a).filePath(QStringLiteral("escape"));
    check(directoryLink(outside, link), "create real directory link escape fixture");
    check(second.filePath(QStringLiteral("escape/future.bin")).isEmpty() &&
          !second.saveState(withFile(QStringLiteral("escape/future.bin"))) &&
          second.relativePath(QDir(link).filePath(QStringLiteral("future.bin"))).isEmpty(),
          "existing junction or symlink cannot escape project for a nonexistent file");
    check(!first.create(QDir(link).filePath(QStringLiteral("new-project"))) &&
          !QFileInfo::exists(QDir(outside).filePath(QStringLiteral("new-project"))) && first.name() == QLatin1String("B"),
          "creation refuses a linked ancestor before creating any outside folder");
#ifdef Q_OS_WIN
    check(QDir().rmdir(link) && QFileInfo(outside).isDir(), "remove only fixture junction; target stays intact");
#else
    check(QFile::remove(link) && QFileInfo(outside).isDir(), "remove only fixture symlink; target stays intact");
#endif
    // A failed target did not release A's lock.
    telemetry_client::ProjectState third;
    check(!third.open(a), "refused target keeps current writer lock");
    const auto named = fixture.filePath(QStringLiteral("Named"));
    const auto alias = QString::fromUtf8("Workbench \xCE\xB1");
    {
        telemetry_client::ProjectState project;
        check(project.create(named) && project.name() == QLatin1String("Named"), "name defaults to folder basename");
        const auto fixedRoot = project.rootPath();
        check(project.setName(QStringLiteral("  ") + alias + QStringLiteral("  ")) && project.name() == alias &&
              project.state().value(QStringLiteral("projectName")).toString() == alias &&
              project.rootPath() == fixedRoot && QFileInfo(named).isDir(),
              "display name is trimmed and saved without renaming folder");
        check(project.open(named) && project.name() == alias, "display alias survives owner reopen");
        const auto nameSaved = read(marker(named));
        for (const auto& invalid : {QString(), QStringLiteral("   "), QString(121, QChar(u'x')),
                 QStringLiteral("bad\nname"), QStringLiteral("bad\tname"), QStringLiteral("bad\0name"),
                 QStringLiteral("name\n"), QStringLiteral("bad") + QChar(0x7f) + QStringLiteral("name"),
                 QStringLiteral("bad") + QChar(0x2028) + QStringLiteral("name")}) {
            check(!project.setName(invalid) && project.name() == alias && read(marker(named)) == nameSaved,
                  "invalid display name preserves durable name and current alias");
        }
        check(!project.saveState({{QStringLiteral("projectName"), 123}}) && project.name() == alias &&
              read(marker(named)) == nameSaved, "raw state cannot bypass display name validation");
        const auto nameBackup = QDir(named).filePath(QStringLiteral(".telemetry/name-backup.json"));
        check(QFile::rename(marker(named), nameBackup) && QDir().mkpath(marker(named)), "prepare rename metadata write refusal");
        check(!project.setName(QStringLiteral("Not published")) && project.name() == alias && !project.error().isEmpty(),
              "failed alias publication preserves name and reports error");
        check(QDir().rmdir(marker(named)) && QFile::rename(nameBackup, marker(named)) && read(marker(named)) == nameSaved,
              "previous named manifest survives failed rename");
        const auto boundary = QString::fromUtf8("\xF0\x9F\x98\x80").repeated(60);
        check(boundary.size() == 120 && project.setName(boundary) && project.name() == boundary,
              "120 UTF-16 code units including paired emoji are accepted");
        check(!project.setName(boundary + QStringLiteral("x")) && project.name() == boundary,
              "name limit is 120 UTF-16 code units");
        check(project.setName(alias), "restore expected display alias before independent open");
    }
    telemetry_client::ProjectState reopened;
    check(reopened.open(named) && reopened.name() == alias && reopened.rootPath() == QFileInfo(named).canonicalFilePath(),
          "new owner reads persisted alias after lock release");
    std::printf("ProjectState: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
