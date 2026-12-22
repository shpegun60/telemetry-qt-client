// Projects from before the project file: one conversion, safe to repeat or
// interrupt, that moves no data, a real recording past MAX_PATH included. MIT.
#include "recording/ProjectTraces.hpp"
#include "recording/MultiHistoryFixture.hpp"
#include "project/ProjectState.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLockFile>
#include <QtCore/QMap>
#include <QtCore/QTemporaryDir>
#include <cstdio>

using telemetry_client::ProjectState;
namespace {
unsigned checks = 0, failures = 0;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::fprintf(stderr, "Migration check %u failed: %s\n", checks, message);
    }
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QString canonical(const QString& path) { return QFileInfo(path).canonicalFilePath(); }
QString manifest(const QString& folder) { return folder + QStringLiteral("/.telemetry/project.json"); }
// What an earlier version wrote: version 1, the name an alias in the state.
QByteArray older(const QJsonObject& state)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("telemetry-project")},
                                     {QStringLiteral("version"), 1}, {QStringLiteral("state"), state}}).toJson();
}
QJsonObject withAlias(QJsonObject state, const QString& alias)
{
    state.insert(QStringLiteral("projectName"), alias);
    return state;
}
// Every file under folder with its bytes' digest, by relative path.
QMap<QString, QByteArray> digests(const QString& folder)
{
    QMap<QString, QByteArray> found;
    QDirIterator files(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const auto path = files.next();
        QFile file(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (file.open(QIODevice::ReadOnly) && hash.addData(&file))
            found.insert(QDir(folder).relativeFilePath(path), hash.result());
    }
    return found;
}
struct Converted {
    int count = 0;
    QString name, file;
};
void listen(ProjectState& project, Converted& seen)
{
    QObject::connect(&project, &ProjectState::converted, &project, [&seen](const QString& name, const QString& file) {
        ++seen.count;
        seen.name = name;
        seen.file = file;
    });
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir fixture;
    if (!fixture.isValid())
        return 2;
    const auto home = canonical(fixture.path());
    const QJsonObject state{
        {QStringLiteral("openFiles"), QJsonArray{QJsonObject{{QStringLiteral("path"), QStringLiteral("files/a.txt")},
                                                             {QStringLiteral("viewMode"), QStringLiteral("hex")}}}},
        {QStringLiteral("watchlist"), QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("intervalMs"), 100},
                                                  {QStringLiteral("mode"), QStringLiteral("readMany")},
                                                  {QStringLiteral("fields"), QJsonArray{QJsonObject{
                                                      {QStringLiteral("group"), QStringLiteral("measure")},
                                                      {QStringLiteral("name"), QStringLiteral("Voltage")}}}}}}};

    // An older project with its display alias: asked about, then converted.
    const auto bench = home + QStringLiteral("/bench-a");
    const auto benchFile = bench + QStringLiteral("/Voltage bench.tproj");
    check(write(manifest(bench), older(withAlias(state, QStringLiteral("Voltage bench")))) &&
          write(bench + QStringLiteral("/files/a.txt"), "kept\n"), "an earlier version's project");
    {
        ProjectState project;
        Converted seen;
        listen(project, seen);
        const QVariantMap asked{{QStringLiteral("name"), QStringLiteral("Voltage bench")},
                                {QStringLiteral("fileName"), QStringLiteral("Voltage bench.tproj")}};
        check(project.olderProject(bench) == asked && project.olderProject(manifest(bench)) == asked,
              "its folder and its project.json both name it and the file it gets");
        check(!QFileInfo::exists(benchFile) && QFileInfo::exists(manifest(bench)), "asking converts nothing");
        check(project.open(manifest(bench)) && project.file() == canonical(benchFile) &&
              project.name() == QStringLiteral("Voltage bench") && project.rootPath() == canonical(bench),
              "opening converts it: the alias becomes the file's name, the folder stays the root");
        check(!QFileInfo::exists(manifest(bench)) && QFileInfo::exists(bench + QStringLiteral("/.telemetry/project.lock")),
              "project.json is gone; the lock is where earlier versions take it");
        const auto written = QJsonDocument::fromJson(read(benchFile)).object();
        check(written.value(QStringLiteral("version")).toInt() == 2 &&
              written.value(QStringLiteral("state")).toObject() == state &&
              project.state() == state.toVariantMap(), "the state comes across whole, without the alias");
        check(seen.count == 1 && seen.name == QStringLiteral("Voltage bench") && seen.file == canonical(benchFile),
              "the conversion is reported once, for the Log");
        check(read(bench + QStringLiteral("/files/a.txt")) == "kept\n" && project.olderProject(bench).isEmpty(),
              "files stay where they were, and it is no longer an older project");
    }
    {
        ProjectState again;
        Converted seen;
        listen(again, seen);
        check(again.open(bench) && again.file() == canonical(benchFile) && again.state() == state.toVariantMap() &&
              seen.count == 0, "run twice: the second open just opens the .tproj");
    }

    // The folder's name when there was no alias; a name a file cannot carry.
    const auto plain = home + QStringLiteral("/rig-b");
    const auto odd = home + QStringLiteral("/odd");
    check(write(manifest(plain), older(state)) &&
          write(manifest(odd), older(withAlias(state, QStringLiteral("A/B: test?")))), "older projects without and with an odd alias");
    {
        ProjectState project;
        check(project.olderProject(plain).value(QStringLiteral("name")) == QStringLiteral("rig-b") && project.open(plain) &&
              project.file() == canonical(plain) + QStringLiteral("/rig-b.tproj"), "no alias: the folder's name");
        check(project.olderProject(odd).value(QStringLiteral("fileName")) == QStringLiteral("A_B_ test_.tproj") &&
              project.open(odd) && project.name() == QStringLiteral("A_B_ test_"),
              "an alias a file cannot carry loses only those characters");
    }

    // An earlier version still has it open: its lock refuses, nothing is written.
    const auto held = home + QStringLiteral("/held");
    check(write(manifest(held), older(withAlias(state, QStringLiteral("Held bench")))), "an older project in use");
    const auto heldBytes = read(manifest(held));
    {
        QLockFile earlier(held + QStringLiteral("/.telemetry/project.lock"));
        earlier.setStaleLockTime(0);
        ProjectState project;
        check(earlier.tryLock(0) && !project.open(held) &&
              project.error() == QStringLiteral("Held bench is already open in another Telemetry Client window. "
                                                "Switch to that window to work with it.") &&
              read(manifest(held)) == heldBytes && ProjectState::projectFiles(held).isEmpty(),
              "an earlier version's lock refuses the conversion before anything is written");
    }

    // Interrupted: a write cut short, and a conversion cut before the manifest went.
    const auto cut = home + QStringLiteral("/cut");
    check(write(manifest(cut), older(withAlias(state, QStringLiteral("Cut bench")))) &&
          write(cut + QStringLiteral("/Cut bench.tproj.Xy12ab"), "{\"format\":"), "a write cut short left its temporary file");
    {
        ProjectState project;
        check(project.open(cut) && project.name() == QStringLiteral("Cut bench") && !QFileInfo::exists(manifest(cut)) &&
              project.state() == state.toVariantMap(), "the conversion runs again from the start");
    }
    check(write(manifest(cut), older(withAlias(state, QStringLiteral("Cut bench")))), "the manifest as a crash before its removal left it");
    {
        ProjectState project;
        Converted seen;
        listen(project, seen);
        check(project.open(cut) && project.file() == canonical(cut) + QStringLiteral("/Cut bench.tproj") && seen.count == 0 &&
              !QFileInfo::exists(manifest(cut)) && project.state() == state.toVariantMap(),
              "the .tproj is the project; the leftover manifest goes");
    }

    // Unreadable or unsupported manifests: refused, nothing written or removed.
    const auto broken = home + QStringLiteral("/broken");
    for (const auto& bytes : {QByteArray("{broken"),
             QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("telemetry-project")},
                                       {QStringLiteral("version"), 2}, {QStringLiteral("state"), QJsonObject{}}}).toJson(),
             older(QJsonObject{{QStringLiteral("openFiles"),
                                QJsonArray{QJsonObject{{QStringLiteral("path"), QStringLiteral("../evil")}}}}})}) {
        ProjectState project;
        check(write(manifest(broken), bytes) && !project.open(broken) && !project.active() &&
              read(manifest(broken)) == bytes && ProjectState::projectFiles(broken).isEmpty(),
              "a manifest that cannot be converted stays as it was");
    }

    // A real recording past MAX_PATH: the same bytes, and it opens again.
    // Deep enough that the project lock passes MAX_PATH too: the project is
    // made, left and opened again in this one process.
    auto deep = home;
    while (deep.size() < 245)
        deep += QStringLiteral("/a-folder-deep-in-the-measurements");
    deep += QStringLiteral("/deep");
    QString database;
    QMap<QString, QByteArray> before;
    {
        ProjectState project;
        telemetry_client::checks::MultiHistoryFixture recording;
        check(project.create(deep + QStringLiteral("/deep.tproj")) &&
              recording.create(project, QStringLiteral("a-recording-whose-path-passes-max-path")),
              "a real recording in a deep project");
        database = recording.database;
        check(database.size() > 260 && (deep + QStringLiteral("/.telemetry/project.lock")).size() > 260,
              "its database and its project lock are past MAX_PATH");
        const auto saved = QJsonDocument::fromJson(read(project.file())).object().value(QStringLiteral("state")).toObject();
        // As an earlier version would have left it.
        check(write(manifest(deep), older(withAlias(saved, QStringLiteral("Deep bench")))), "the deep project as an older one");
    }
    check(QFile::remove(deep + QStringLiteral("/deep.tproj")), "without its project file");
    before = digests(deep + QStringLiteral("/devices"));
    {
        ProjectState project;
        check(project.open(deep) && project.name() == QStringLiteral("Deep bench") && !QFileInfo::exists(manifest(deep)),
              "the deep older project converts");
        check(!before.isEmpty() && digests(deep + QStringLiteral("/devices")) == before,
              "the recording's bytes are the same after the conversion");
        telemetry_client::HistoryReader reader;
        telemetry_client::ProjectTraces view(&project, &reader);
        check(view.open(database) &&
                  telemetry_client::checks::waitHistory([&] { return !view.busy() && !view.loading(); }) &&
                  !view.runs().isEmpty() && view.problem().isEmpty(),
              "and the converted project opens it again");
    }
    std::printf("ProjectMigration: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
