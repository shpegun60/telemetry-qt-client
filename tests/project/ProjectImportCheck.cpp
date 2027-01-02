// QtCore worker responsiveness, cancellation, publication and lifetime checks. MIT.
#include "project/ProjectCopy.hpp"
#include "project/ProjectImport.hpp"
#include "project/ProjectState.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <atomic>
#include <cstdio>
#include <functional>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
unsigned checks = 0, failures = 0;
// Windows goes on after a fault in what a thread does as it ends, and only writes it down.
std::atomic<unsigned> faults{0};
#ifdef Q_OS_WIN
LONG CALLBACK seen(EXCEPTION_POINTERS* what)
{
    if (what->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
        ++faults;
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif
void check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::fprintf(stderr, "Import check %u failed: %s\n", checks, message);
    }
}
bool await(const std::function<bool()>& done)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
    return done();
}
bool write(const QString& path, const QByteArray& bytes)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool directoryLink(const QString& target, const QString& link)
{
#ifdef Q_OS_WIN
    const auto paths = target + link;
    if (paths.contains(QChar(u'"')) || paths.contains(QChar(u'%')) ||
        paths.contains(QChar(u'\r')) || paths.contains(QChar(u'\n'))) return false;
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
bool removeLink(const QString& link)
{
#ifdef Q_OS_WIN
    return QDir().rmdir(link);
#else
    return QFile::remove(link);
#endif
}
bool noStaging(const telemetry_client::ProjectState& project)
{
    return QDir(project.stateRoot()).entryList({QStringLiteral("import-*")}, QDir::Files | QDir::Hidden).isEmpty();
}
} // namespace

int main(int argc, char** argv)
{
#ifdef Q_OS_WIN
    AddVectoredExceptionHandler(1, seen);
#endif
    QCoreApplication app(argc, argv);
    QTemporaryDir fixture;
    if (!fixture.isValid()) return 2;
    const auto folder = fixture.filePath(QStringLiteral("project"));
    const auto source = fixture.filePath(QStringLiteral("source/config.bin"));
    const QByteArray bytes("\0one\xfftwo", 8);
    telemetry_client::ProjectState project;
    telemetry_client::ProjectImport importer(&project);
    check(write(source, bytes), "create binary source outside project as explicit import input");
    check(!importer.start(source) && !importer.active() && !importer.error().isEmpty(), "no project refuses before starting worker");
    check(project.create(folder + QStringLiteral("/project.tproj")), "create project fixture");
    check(!importer.start(fixture.path()) && !importer.active(), "directory source refused synchronously");
    unsigned finished = 0;
    bool ownerThread = true;
    QString local, error;
    QObject::connect(&importer, &telemetry_client::ProjectImport::finished, &app,
        [&](const QString& result, const QString& why) {
            ++finished;
            ownerThread &= QThread::currentThread() == app.thread();
            local = result; error = why;
        }, Qt::DirectConnection);
    check(importer.start(source) && importer.active() && !importer.start(source), "one active import; no second worker admission");
    check(await([&] { return !importer.active(); }) && finished == 1 && ownerThread && error.isEmpty(),
          "completion arrives once on owner thread after worker cleanup");
    const auto first = local;
    check(local == project.filePath(QStringLiteral("imports/config.bin")) && read(local) == bytes && read(source) == bytes &&
          importer.progress() == 1 && noStaging(project), "exact copy published inside imports with no leftover staging");
    const auto secondSource = fixture.filePath(QStringLiteral("second/config.bin"));
    const QByteArray secondBytes("different");
    check(write(secondSource, secondBytes) && importer.start(secondSource) && await([&] { return !importer.active(); }),
          "another file with the same basename imports asynchronously");
    check(finished == 2 && error.isEmpty() && local == project.filePath(QStringLiteral("imports/config-1.bin")) &&
          read(local) == secondBytes && read(first) == bytes, "basename collisions never overwrite earlier copy");
    const auto empty = fixture.filePath(QStringLiteral("empty.bin"));
    check(write(empty, {}) && importer.start(empty) && await([&] { return !importer.active(); }) && error.isEmpty() &&
          QFileInfo(local).isFile() && QFileInfo(local).size() == 0, "empty regular file is a successful import");

    const auto big = fixture.filePath(QStringLiteral("large.bin"));
    QFile large(big);
    if (!large.open(QIODevice::WriteOnly)) {
        check(false, "open large-file cancellation fixture");
        return 1;
    }
    check(large.resize(128LL * 1024 * 1024), "prepare bounded large-file cancellation fixture");
    large.close();
    auto count = finished;
    check(importer.start(big), "large import starts without copying on GUI thread");
    importer.cancel();
    check(await([&] { return !importer.active(); }) && finished == count + 1 && local.isEmpty() && !error.isEmpty() &&
          !QFileInfo::exists(project.filePath(QStringLiteral("imports/large.bin"))) && noStaging(project),
          "cancellation before publication removes partial and final copies");

    // The name an import has on the disk while it is copied, and all a killed program leaves of it.
    const auto staged = [&] {
        return QDir(project.stateRoot()).entryList({QStringLiteral("import-*")}, QDir::Files | QDir::Hidden);
    };
    check(importer.start(big), "large import starts again");
    // On Linux the system keeps a file without a name until it is whole, and nothing is to be seen here meanwhile.
    QStringList running;
    check(await([&] {
        const bool copies = importer.progress() > 0;
        if (running.isEmpty()) running = staged();
        return !running.isEmpty() || copies || !importer.active();
    }), "it is on its way");
    {
        // Another window has no part in it: the project is this one's.
        telemetry_client::ProjectState other;
        const bool refused = running.size() <= 1 && !other.open(project.file());
        // What it took away would be missing when the copy is whole.
        const bool left = running.size() == 1 && staged() == running;
        check(refused && (left || (await([&] { return !importer.active(); }) && error.isEmpty() && QFileInfo(local).size() == QFileInfo(big).size())),
              "another window refused the project leaves a running import's file");
    }
    importer.cancel();
    check(await([&] { return !importer.active(); }) && noStaging(project), "it is cancelled");
    if (running.isEmpty()) running << QStringLiteral("import-9c1f4a52-6f0e-4d53-9a51-2f6f3f0c8b11.part");
    else std::printf("an import is copied as %s\n", qPrintable(running.first()));
    const auto leftOver = QDir(project.stateRoot()).filePath(running.first());
    check(write(leftOver, "half a copy"), "a killed program leaves it");
    {
        telemetry_client::ProjectCopy copier(&project);
        bool done = false;
        QObject::connect(&copier, &telemetry_client::ProjectCopy::finished, &app, [&] { done = true; });
        const auto copy = fixture.filePath(QStringLiteral("copy"));
        check(copier.start(copy + QStringLiteral("/copy.tproj"), project.state(), false) && await([&] { return done; }) &&
              QFileInfo::exists(copy + QStringLiteral("/copy.tproj")) &&
              !QFileInfo::exists(copy + QStringLiteral("/.telemetry/") + running.first()), "Save as leaves it out");
    }
    const auto own = project.file();
    check(project.close() && project.open(own) && !QFileInfo::exists(leftOver) && noStaging(project),
          "and the project removes it when it is opened");

    const auto responsive = fixture.filePath(QStringLiteral("responsive.bin"));
    check(write(responsive, QByteArray(16 * 1024 * 1024, 'r')), "prepare actual responsiveness source");
    unsigned beats = 0;
    QTimer heartbeat;
    heartbeat.setInterval(1);
    QObject::connect(&heartbeat, &QTimer::timeout, &app, [&] { ++beats; });
    heartbeat.start();
    check(importer.start(responsive) && await([&] { return !importer.active(); }) && error.isEmpty() && beats > 0 &&
          QFileInfo(local).size() == 16 * 1024 * 1024, "GUI event loop remains responsive during large copy");
    heartbeat.stop();

    const auto pressure = fixture.filePath(QStringLiteral("pressure.bin"));
    check(write(pressure, QByteArray(16 * 1024 * 1024, 'p')), "prepare progress coalescing source");
    unsigned updates = 0;
    auto progressConnection = QObject::connect(&importer, &telemetry_client::ProjectImport::stateChanged,
                                               &app, [&] { ++updates; });
    check(importer.start(pressure), "progress pressure import admitted");
    QElapsedTimer pressureWait;
    pressureWait.start();
    const auto pressureTarget = project.filePath(QStringLiteral("imports/pressure.bin"));
    // Deliberately hold the GUI without processing events while the worker
    // copies many chunks. It must retain one progress event, not one per chunk.
    while (!QFileInfo::exists(pressureTarget) && pressureWait.elapsed() < 15000)
        QThread::msleep(1);
    check(QFileInfo::exists(pressureTarget) && await([&] { return !importer.active(); }) && error.isEmpty() &&
          updates <= 3 && noStaging(project), "progress queue is bounded while GUI delivery is paused");
    QObject::disconnect(progressConnection);

    count = finished;
    {
        telemetry_client::ProjectImport temporary(&project);
        QObject::connect(&temporary, &telemetry_client::ProjectImport::finished, &app,
                         [&](const QString&, const QString&) { ++finished; });
        check(temporary.start(big), "owned worker starts before immediate owner destruction");
    }
    QCoreApplication::processEvents();
    check(finished == count && noStaging(project), "owner destruction cancels and joins; no late completion or staging");

    const auto imports = project.filePath(QStringLiteral("imports"));
    const auto kept = project.filePath(QStringLiteral("saved-imports"));
    check(QDir().rename(imports, kept) && write(imports, "not a directory"), "prepare deterministic destination I/O refusal");
    check(importer.start(source) && await([&] { return !importer.active(); }) && local.isEmpty() && !error.isEmpty() && noStaging(project),
          "worker destination error is visible and leaves no partial copy");
    check(QFile::remove(imports) && QDir().rename(kept, imports), "restore only owned fixture destination");

    const auto outside = fixture.filePath(QStringLiteral("outside"));
    const auto link = fixture.filePath(QStringLiteral("source-link"));
    check(QDir().mkpath(outside) && directoryLink(QFileInfo(source).absolutePath(), link), "create actual linked source ancestor");
    check(!importer.start(QDir(link).filePath(QStringLiteral("config.bin"))) && !importer.active(), "linked source ancestor is refused before any worker");
    check(removeLink(link), "remove only source fixture link");
    check(QDir().rename(imports, kept) && directoryLink(outside, imports), "replace imports by actual outside junction or symlink");
    check(!importer.start(source) && !importer.active() && QDir(outside).entryList(QDir::Files | QDir::Hidden).isEmpty(),
          "outside destination link cannot receive imported or staging files");
    check(removeLink(imports) && QDir().rename(kept, imports), "restore only owned destination fixture link");

    // The owner may disappear directly from its public completion notification.
    auto* deleted = new telemetry_client::ProjectImport(&project);
    const QPointer<telemetry_client::ProjectImport> alive(deleted);
    QObject::connect(deleted, &telemetry_client::ProjectImport::stateChanged, &app, [deleted] {
        if (!deleted->active()) delete deleted;
    });
    check(deleted->start(source) && await([&] { return alive.isNull(); }) && noStaging(project),
          "direct deletion from terminal stateChanged is safe after joining worker");
    check(faults == 0, "no worker touches memory that is gone, as it ends either");
    std::printf("ProjectImport: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
