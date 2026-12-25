// Save project as: a whole project copied off the GUI thread, what it leaves
// out, Cancel and a failed read leaving nothing, and a real recording copied
// past MAX_PATH that the copy opens again. MIT.
#include "recording/ProjectTraces.hpp"
#include "recording/MultiHistoryFixture.hpp"
#include "project/ProjectCopy.hpp"
#include "project/ProjectState.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QStringList>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <algorithm>
#include <cstdio>
#include <memory>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

using telemetry_client::ProjectCopy;
using telemetry_client::ProjectState;
namespace {
unsigned checks = 0, failures = 0;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::fprintf(stderr, "Copy check %u failed: %s\n", checks, message);
    }
}
bool write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QString canonical(const QString& path) { return QFileInfo(path).canonicalFilePath(); }
QString native(const QString& path) { return QDir::toNativeSeparators(path); }
bool await(const std::function<bool()>& done, int timeout = 30000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return done();
}
// Every file under folder with its digest, by relative path.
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
// When every file under folder was written, by relative path.
QMap<QString, QDateTime> times(const QString& folder)
{
    QMap<QString, QDateTime> found;
    QDirIterator files(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QFileInfo info(files.next());
        found.insert(QDir(folder).relativeFilePath(info.filePath()), info.lastModified());
    }
    return found;
}
bool age(const QString& path, int days)
{
    QFile file(path);
    return file.open(QIODevice::ReadWrite) &&
           file.setFileTime(QDateTime::currentDateTime().addDays(-days), QFileDevice::FileModificationTime);
}
struct Outcome {
    int count = 0;
    QString file, error;
    bool cancelled = false;
};
QVariantMap stateOf(const QString& file)
{
    QFile input(file);
    if (!input.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(input.readAll()).object().value(QStringLiteral("state")).toObject().toVariantMap();
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir fixture;
    if (!fixture.isValid())
        return 2;
    const auto home = canonical(fixture.path());
    const auto source = home + QStringLiteral("/bench-a");
    const auto copies = home + QStringLiteral("/copies");
    QDir().mkpath(copies);

    // A project with files, an import, a device copy, layouts and a real recording.
    ProjectState project;
    telemetry_client::checks::MultiHistoryFixture recording;
    check(project.create(source + QStringLiteral("/bench-a.tproj")) &&
          recording.create(project, QStringLiteral("history")), "a project with a real recording");
    const auto database = QDir(source).relativeFilePath(recording.database);
    check(write(source + QStringLiteral("/files/notes.txt"), "notes\n") &&
          write(source + QStringLiteral("/imports/capture.bin"), QByteArray(70000, '\x5a')) &&
          write(source + QStringLiteral("/devices/bench [1]/config/settings.bin"), "settings") &&
          write(source + QStringLiteral("/.telemetry/layout.json"), "{}") &&
          write(source + QStringLiteral("/devices/multi/recordings/history.sqlite-shm"), "index") &&
          write(source + QStringLiteral("/devices/multi/recordings/history.sqlite.lock"), "1") &&
          write(source + QStringLiteral("/.telemetry/import-0123.part"), "staging") &&
          write(source + QStringLiteral("/.telemetry/import-0123.part.aBcDeF"), "staging"), "its files, and what a copy leaves out");
    const QVariantMap state{
        {QStringLiteral("openFiles"), QVariantList{QVariantMap{{QStringLiteral("path"), QStringLiteral("files/notes.txt")}}}},
        {QStringLiteral("recordingView"), QVariantMap{{QStringLiteral("database"), database}}}};
    check(project.saveState(state), "its state saved");
    // Two kept Modbus maps: the newest by its time is the one exported without the device.
    const auto mapOld = QStringLiteral(".telemetry/models/Alpha/telemetry/modbus.bin");
    const auto mapNew = QStringLiteral(".telemetry/models/Beta/telemetry/modbus.bin");
    check(write(source + QLatin1Char('/') + mapOld, "old") && write(source + QLatin1Char('/') + mapNew, "new") &&
          age(source + QLatin1Char('/') + mapOld, 30) && age(source + QLatin1Char('/') + mapNew, 1) &&
          age(source + QStringLiteral("/imports/capture.bin"), 400), "files written at different times");
    // Another project's file beside it, as a copy made in Explorer leaves one.
    const QByteArray otherProject("{\"format\":\"telemetry-project\",\"version\":2,\"state\":{\"mine\":\"the other project\"}}");
    const auto beside = source + QStringLiteral("/bench-b.tproj");
    check(write(beside, otherProject), "another project file in the folder");
    const auto sourceTimes = times(source);
    const auto sourceFiles = digests(source);

    ProjectCopy copier(&project);
    Outcome outcome;
    QObject::connect(&copier, &ProjectCopy::finished, &app, [&](const QString& file, const QString& error, bool cancelled) {
        ++outcome.count;
        outcome.file = file;
        outcome.error = error;
        outcome.cancelled = cancelled;
    });
    const auto run = [&](const QString& file, bool leaveRecordingsOut) {
        outcome = {};
        return copier.start(file, project.state(), leaveRecordingsOut) &&
               await([&] { return outcome.count == 1 && !copier.active(); });
    };

    // What it takes, measured off the GUI thread; the drive's room.
    copier.measure();
    check(await([&] { return copier.projectBytes() > 0; }) && copier.recordingBytes() > 0 &&
          copier.recordingBytes() < copier.projectBytes(), "measure: the project's bytes and its recordings'");
    const auto room = copier.space(copies + QStringLiteral("/not-there-yet/deeper"));
    check(!room.value(QStringLiteral("volume")).toString().isEmpty() && room.value(QStringLiteral("free")).toLongLong() > 0,
          "the drive a new folder would be on, and its free space");
    check(ProjectCopy::sizeText(3650722201) == QStringLiteral("3.4 GB"), "sizes in the user's units");

    // A whole copy: every file the same, the exclusions left out, the .tproj last.
    const auto copyA = copies + QStringLiteral("/rig-b/rig-b.tproj");
    check(run(copyA, false) && outcome.error.isEmpty() && !outcome.cancelled && outcome.file == canonical(copyA),
          "Save as makes the copy and reports its file");
    auto copied = digests(copies + QStringLiteral("/rig-b"));
    bool same = true;
    for (auto it = sourceFiles.cbegin(); it != sourceFiles.cend(); ++it) {
        const bool out = it.key() == QStringLiteral("bench-a.tproj") || it.key() == QStringLiteral("bench-b.tproj") || it.key().endsWith(QStringLiteral(".lock")) ||
                         it.key().endsWith(QStringLiteral("-shm")) || it.key().contains(QStringLiteral("/import-0123.part"));
        same = same && (out ? !copied.contains(it.key()) : copied.value(it.key()) == it.value());
    }
    check(same && copied.contains(database) && copied.contains(QStringLiteral("rig-b.tproj")),
          "every file the same bytes; the project file, locks, -shm and staging left out");
    check(stateOf(copyA) == state, "the copy's .tproj holds the state");
    const auto copyTimes = times(copies + QStringLiteral("/rig-b"));
    int another = 0;
    for (auto it = copyTimes.cbegin(); it != copyTimes.cend(); ++it)
        if (sourceTimes.contains(it.key()) && sourceTimes.value(it.key()) != it.value()) {
            if (!another++)
                std::printf("%s: written %s, in the copy %s\n", qPrintable(it.key()),
                            qPrintable(sourceTimes.value(it.key()).toString(Qt::ISODateWithMs)), qPrintable(it.value().toString(Qt::ISODateWithMs)));
        }
    std::printf("%lld files copied, %d with another time\n", static_cast<long long>(copyTimes.size()), another);
    check(another == 0 && copyTimes.size() > 5, "every file keeps the time it was written");
    check(copyTimes.value(mapOld) < copyTimes.value(mapNew), "so the newest kept Modbus map is the same one in the copy");
    check(digests(source) == sourceFiles && project.file() == canonical(source + QStringLiteral("/bench-a.tproj")),
          "the project stays as it is");
    {
        ProjectState opened;
        check(opened.open(copyA) && opened.name() == QStringLiteral("rig-b") && opened.state() == state,
              "the copy opens as a project of its own");
        check(ProjectState::projectFiles(copies + QStringLiteral("/rig-b")) == QStringList{QStringLiteral("rig-b.tproj")} &&
              opened.close() && opened.open(copies + QStringLiteral("/rig-b")) && opened.name() == QStringLiteral("rig-b"),
              "and by its folder: the other project's file is not in it");
    }
    // A copy named as the other project is this project all the same, and the other one's file stays.
    check(run(copies + QStringLiteral("/bench-b/bench-b.tproj"), false) && outcome.error.isEmpty() &&
          stateOf(copies + QStringLiteral("/bench-b/bench-b.tproj")) == state && digests(source) == sourceFiles,
          "a copy named as the other project holds this one's state");

    // Recordings left out: the folder and the recordingView go.
    const auto copyB = copies + QStringLiteral("/rig-c/rig-c.tproj");
    check(run(copyB, true) && outcome.error.isEmpty(), "a copy without recordings");
    copied = digests(copies + QStringLiteral("/rig-c"));
    check(!copied.contains(database) && copied.contains(QStringLiteral("files/notes.txt")) &&
          !QFileInfo::exists(copies + QStringLiteral("/rig-c/devices/multi/recordings")) &&
          !stateOf(copyB).contains(QStringLiteral("recordingView")) &&
          stateOf(copyB).value(QStringLiteral("openFiles")) == state.value(QStringLiteral("openFiles")),
          "no recordings, no recordingView, the rest as it was");

    // The folder is always new.
    check(!copier.start(copyA, state, false) && copier.error() ==
              QStringLiteral("%1 already exists. Choose another name or location.").arg(native(copies + QStringLiteral("/rig-b"))),
          "a folder that exists is refused");

    // Cancel: nothing left, the folders it made above the new one included.
    const auto copyD = copies + QStringLiteral("/made/above/rig-d/rig-d.tproj");
    outcome = {};
    check(copier.start(copyD, state, false), "a copy started");
    copier.cancel();
    check(await([&] { return outcome.count == 1; }) && outcome.cancelled && outcome.file.isEmpty() && outcome.error.isEmpty() &&
          !QFileInfo::exists(copies + QStringLiteral("/made")) && QFileInfo(copies).isDir(),
          "Cancel at once leaves nothing it made, and keeps the folder that was there");
    check(write(source + QStringLiteral("/files/big.bin"), QByteArray(96 * 1024 * 1024, '\x11')), "a large file to stop in");
    const auto copyE = copies + QStringLiteral("/rig-e/rig-e.tproj");
    outcome = {};
    bool cancelledMidway = false;
    const auto midway = QObject::connect(&copier, &ProjectCopy::stateChanged, &app, [&] {
        if (copier.active() && copier.copied() > 0 && !cancelledMidway) {
            cancelledMidway = true;
            copier.cancel();
        }
    });
    check(copier.start(copyE, state, false) && await([&] { return outcome.count == 1; }) && cancelledMidway &&
          outcome.cancelled && !QFileInfo::exists(copies + QStringLiteral("/rig-e")) && digests(source).size() == sourceFiles.size() + 1,
          "Cancel in the middle removes every file and folder the copy made");
    QObject::disconnect(midway);
    check(QFile::remove(source + QStringLiteral("/files/big.bin")), "the large file gone again");

    // On the disk itself before the copy is a project: each file is flushed whole, a large one in
    // parts too, and the .tproj comes after all of them. Until then the folder holds no project
    // at all: killed at any moment, the program leaves none that opens without its files.
    {
        struct Disk {
            QStringList whole;
            int parts = 0;
            bool projectThere = false;
            QString refuses;
        };
        const auto disk = std::make_shared<Disk>();
        const auto made = copies + QStringLiteral("/rig-g");
        ProjectCopy careful(&project, nullptr, [disk, made, source](QFile& file, QString& why) {
            const auto relative = QDir(made).relativeFilePath(file.fileName());
            disk->projectThere = disk->projectThere || !ProjectState::projectFiles(made).isEmpty();
            if (relative == disk->refuses) {
                why = QStringLiteral("the disk is gone");
                return false;
            }
            (file.flush() && file.size() == QFileInfo(source + QLatin1Char('/') + relative).size() ? disk->whole << relative
                                                                                                     : disk->whole);
            ++disk->parts;
            return true;
        });
        Outcome ended;
        QObject::connect(&careful, &ProjectCopy::finished, &app, [&](const QString& file, const QString& error, bool cancelled) {
            ended = {ended.count + 1, file, error, cancelled};
        });
        check(write(source + QStringLiteral("/files/big.bin"), QByteArray(150 * 1024 * 1024, '\x12')), "a file of 150 MiB in the project");
        check(careful.start(made + QStringLiteral("/rig-g.tproj"), state, false) && await([&] { return ended.count == 1; }) &&
              ended.error.isEmpty(), "a copy of it is made");
        auto names = times(made).keys();
        names.removeAll(QStringLiteral("rig-g.tproj"));
        std::sort(disk->whole.begin(), disk->whole.end());
        std::printf("%lld files copied, %lld flushed whole, %d flushes\n", static_cast<long long>(names.size()),
                    static_cast<long long>(disk->whole.size()), disk->parts);
        check(!names.isEmpty() && disk->whole == names, "every file it holds was flushed once it was whole");
        check(disk->parts == names.size() + 2, "the large one in parts of 64 MiB");
        check(!disk->projectThere, "and there was no project file in the folder until then");
        check(QDir(made).removeRecursively(), "the copy removed");
        // A disk that refuses then: the copy is not made, and says which file it was.
        disk->refuses = QStringLiteral("files/notes.txt");
        ended = {};
        check(careful.start(made + QStringLiteral("/rig-g.tproj"), state, false) && await([&] { return ended.count == 1; }) &&
              ended.file.isEmpty() && ended.error ==
                  QStringLiteral("The copy stopped: %1 could not be written: the disk is gone. Nothing was left in %2; bench-a is unchanged.")
                      .arg(native(QStringLiteral("files/notes.txt")), native(made)) &&
              !QFileInfo::exists(made), "a file the disk does not take stops the copy, and nothing is left");
        check(QFile::remove(source + QStringLiteral("/files/big.bin")), "the large file gone again");
    }

#ifdef Q_OS_WIN
    // A file the copy cannot read: it stops, says which, and leaves nothing.
    const auto lockedPath = source + QStringLiteral("/files/held.bin");
    check(write(lockedPath, "held"), "a file another program holds");
    const auto held = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(lockedPath).utf16()), GENERIC_READ,
                                  0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    const auto copyF = copies + QStringLiteral("/rig-f/rig-f.tproj");
    check(held != INVALID_HANDLE_VALUE && run(copyF, false) && !outcome.cancelled && outcome.file.isEmpty() &&
          outcome.error.startsWith(QStringLiteral("The copy stopped: files") + QDir::separator() + QStringLiteral("held.bin could not be read: ")) &&
          outcome.error.endsWith(QStringLiteral(". Nothing was left in %1; bench-a is unchanged.").arg(native(copies + QStringLiteral("/rig-f")))) &&
          !QFileInfo::exists(copies + QStringLiteral("/rig-f")), "a failed read stops the copy, in the designer's words, and leaves nothing");
    if (held != INVALID_HANDLE_VALUE)
        CloseHandle(held);
    check(QFile::remove(lockedPath), "the held file gone again");
#endif

    // A deep target: the recording past MAX_PATH, copied and read again.
    // The copy's folder 250 characters long: its recording and its project
    // lock both pass 260.
    auto deep = home + QStringLiteral("/deep");
    while (deep.size() + 35 < 246)
        deep += QStringLiteral("/a-folder-deep-in-the-measurements");
    deep += QLatin1Char('/') + QString(qMax(1, 246 - int(deep.size()) - 1), QLatin1Char('d'));
    const auto deepFile = deep + QStringLiteral("/far/far.tproj");
    check(run(deepFile, false) && outcome.error.isEmpty() &&
          (QFileInfo(deepFile).absolutePath() + QLatin1Char('/') + database).size() > 260 &&
          (QFileInfo(deepFile).absolutePath() + QStringLiteral("/.telemetry/project.lock")).size() > 260,
          "a copy whose recording and project lock lie past MAX_PATH");
    check(digests(QFileInfo(deepFile).absolutePath()).value(database) == sourceFiles.value(database),
          "the recording's bytes are the same there");
    {
        ProjectState opened;
        check(opened.open(deepFile), "the deep copy opens");
        telemetry_client::HistoryReader reader;
        telemetry_client::ProjectTraces view(&opened, &reader);
        check(view.open(opened.filePath(database)) &&
                  telemetry_client::checks::waitHistory([&] { return !view.busy() && !view.loading(); }) &&
                  !view.runs().isEmpty() && view.problem().isEmpty(),
              "and reads its recording again");
    }
    std::printf("ProjectCopy: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
