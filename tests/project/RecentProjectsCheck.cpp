// The list of recent projects between two windows of the program, a file another program holds,
// and a drive that does not answer. No window, no device. MIT.
//
// Run with add, remove or clear, a list and a path, this program is the other window; with show
// it says what a window started now holds, and with hangs it is one that ends while a file is
// still looked for. With late the drive answers in the very moment the program goes, and with
// exits just after std::exit() was called.
#include "AskApart.hpp"
#include "project/RecentProjects.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEvent>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QMutex>
#include <QtCore/QProcess>
#include <QtCore/QSemaphore>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <tuple>
#ifdef Q_OS_WIN
#include <windows.h>
#include <process.h>
#else
#include <unistd.h>
#endif

using telemetry_client::RecentProjects;
namespace {
unsigned checks = 0, failures = 0;
bool check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::printf("Recent check %u failed: %s\n", checks, message);
    }
    return value;
}
bool await(const std::function<bool()>& done, int timeout = 10000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return done();
}
QStringList names(const RecentProjects& list)
{
    QStringList found;
    for (const auto& entry : list.entries())
        found << entry.toMap().value(QStringLiteral("name")).toString();
    return found;
}
// What a window started now would show.
QStringList inFile(const QString& file) { return names(RecentProjects(file)); }
// Whether anything was posted to this thread.
class Posted final : public QObject {
public:
    bool any = false;
private:
    bool eventFilter(QObject*, QEvent*) override { return any = true; }
};
std::shared_ptr<QSemaphore> gateAtExit;
// Before anything is asked: as the program goes the drive answers, and then no thread may post
// anything to this one. The process ends with 5 if one does.
void postsNothingAtExit(const std::shared_ptr<QSemaphore>& gate)
{
    gateAtExit = gate;
    // The first of these routines to be known is the last to run.
    std::atexit([] {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        gateAtExit->release(10);
        QThread::msleep(200);
        Posted posted;
        QCoreApplication::instance()->installEventFilter(&posted);
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (posted.any)
            _exit(5); // std::_Exit does not link with MinGW in a Debug build
    });
}
// The same from another process, which knows nothing of what this one tried to write.
QStringList elsewhere(const QString& file)
{
    QProcess shows;
    shows.start(QCoreApplication::applicationFilePath(), {QStringLiteral("show"), file});
    shows.waitForFinished(10000);
    return QString::fromUtf8(shows.readAllStandardOutput()).trimmed().split(QLatin1Char('|'), Qt::SkipEmptyParts);
}
// Another window does one thing to the list and closes.
bool otherWindow(const QString& what, const QString& file, const QString& path = {})
{
    return QProcess::execute(QCoreApplication::applicationFilePath(), {what, file, path}) == 0;
}
// Says what was found instead.
bool is(const QStringList& found, const QStringList& wanted)
{
    if (found == wanted)
        return true;
    std::printf("wanted %s\nfound  %s\n", qPrintable(wanted.join(QStringLiteral(", "))), qPrintable(found.join(QStringLiteral(", "))));
    return false;
}
} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // Let go once the application object is gone.
    struct Late {
        std::shared_ptr<QSemaphore> gate = std::make_shared<QSemaphore>();
        bool wanted = false;
        ~Late() { if (wanted) gate->release(10); }
    } late;
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
    const auto what = arguments.value(1), listFile = arguments.value(2), given = arguments.value(3);
    if (what == QStringLiteral("hangs")) {
        // A drive that is gone: the look is under way as the program ends.
        const auto begun = std::make_shared<QSemaphore>();
        RecentProjects list(listFile, nullptr, [begun](const QString&) {
            begun->release();
            QThread::sleep(20);
            return false;
        });
        return begun->tryAcquire(1, 5000) ? 0 : 3;
    }
    if (what == QStringLiteral("late") || what == QStringLiteral("exits")) {
        const bool exits = what == QStringLiteral("exits");
        if (exits)
            postsNothingAtExit(late.gate);
        const auto begun = std::make_shared<QSemaphore>();
        RecentProjects list(listFile, nullptr, [begun, gate = late.gate](const QString&) {
            begun->release();
            gate->acquire();
            return false;
        });
        if (!begun->tryAcquire(1, 5000))
            return 3;
        if (exits)
            std::exit(0);
        late.wanted = true;
        return 0;
    }
    if (!what.isEmpty()) {
        RecentProjects other(listFile);
        if (what == QStringLiteral("add")) other.add(given);
        else if (what == QStringLiteral("remove")) other.remove(given);
        else if (what == QStringLiteral("clear")) other.clear();
        else if (what == QStringLiteral("show")) std::printf("%s\n", names(other).join(QLatin1Char('|')).toUtf8().constData());
        else return 2;
        return 0;
    }

    QTemporaryDir fixture;
    if (!fixture.isValid())
        return 2;
    const QDir home(QFileInfo(fixture.path()).canonicalFilePath());
    const auto file = home.filePath(QStringLiteral("settings/recent-projects.ini"));
    const auto project = [&](const char* name) { return home.filePath(QStringLiteral("%1/%1.tproj").arg(QLatin1String(name))); };

    // Two windows: each adds to what the file holds by then.
    {
        RecentProjects window(file);
        window.add(project("first"));
        check(otherWindow(QStringLiteral("add"), file, project("second")), "another window opens a project");
        window.add(project("third"));
        check(is(inFile(file), {QStringLiteral("third"), QStringLiteral("second"), QStringLiteral("first")}),
              "of projects opened in two windows none is lost, the newest first");
        check(is(names(window), inFile(file)), "this window shows the other's project once it has written its own");
        // The newest use wins, wherever it was.
        check(otherWindow(QStringLiteral("add"), file, project("first")), "the other window opens the oldest one again");
        window.add(project("fourth"));
        check(is(inFile(file), {QStringLiteral("fourth"), QStringLiteral("first"), QStringLiteral("third"), QStringLiteral("second")}),
              "which stays before those opened earlier");
        // Removed there, it is not brought back from here.
        check(otherWindow(QStringLiteral("remove"), file, project("second")) && names(window).contains(QStringLiteral("second")),
              "the other window removes one that this window still shows");
        window.add(project("fifth"));
        check(is(inFile(file), {QStringLiteral("fifth"), QStringLiteral("fourth"), QStringLiteral("first"), QStringLiteral("third")}) &&
              is(names(window), inFile(file)), "it stays removed, here too");
        window.remove(project("fourth"));
        check(otherWindow(QStringLiteral("add"), file, project("sixth")), "one is removed here, and the other window opens a sixth");
        window.replace(project("first"), project("renamed"));
        check(is(inFile(file), {QStringLiteral("sixth"), QStringLiteral("fifth"), QStringLiteral("renamed"), QStringLiteral("third")}),
              "a renamed project keeps its place among those of both windows");
        window.replace(project("third"), project("sixth"));
        check(is(inFile(file), {QStringLiteral("fifth"), QStringLiteral("renamed"), QStringLiteral("sixth")}),
              "one renamed to another's file stands once");
        check(otherWindow(QStringLiteral("clear"), file), "the other window clears the list");
        window.add(project("seventh"));
        check(is(inFile(file), {QStringLiteral("seventh")}), "what it cleared stays cleared");
        for (int i = 0; i < 12; ++i)
            window.add(project(qPrintable(QStringLiteral("p%1").arg(i))));
        check(inFile(file).size() == RecentProjects::limit && inFile(file).first() == QStringLiteral("p11") &&
              inFile(file).last() == QStringLiteral("p2"), "ten are kept, the newest ones");
        check(QFile::remove(file), "the file goes while the window is open");
        window.add(project("eighth"));
        check(inFile(file).size() == RecentProjects::limit && inFile(file).value(1) == QStringLiteral("p11"),
              "it is made again from what the window holds");
        check(QDir(QFileInfo(file).absolutePath()).entryList(QDir::Files | QDir::Hidden) == QStringList{QFileInfo(file).fileName()},
              "no lock is left beside it");
    }
#ifdef Q_OS_WIN
    // Another program holds the file: nothing in it is lost, and the change is kept until it can be written.
    const auto hold = [&] {
        return CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(file).utf16()), GENERIC_READ | GENERIC_WRITE,
                           0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    };
    {
        const auto before = inFile(file);
        RecentProjects window(file);
        auto held = hold();
        window.add(project("while held"));
        check(held != INVALID_HANDLE_VALUE && names(window).value(0) == QStringLiteral("while held"),
              "a project is opened while another program holds the list");
        CloseHandle(held);
        check(is(inFile(file), before), "the list is as it was");
        window.add(project("after"));
        check(is(inFile(file), QStringList{QStringLiteral("after"), QStringLiteral("while held")} + before.mid(0, RecentProjects::limit - 2)),
              "both are written with the next change");
        held = hold();
        window.add(project("last"));
        CloseHandle(held);
    }
    check(inFile(file).value(0) == QStringLiteral("last") && inFile(file).value(1) == QStringLiteral("after"),
          "or when the window closes");
    // A program that only reads the file, as a backup or a scanner does, lets it be read and
    // written, and not replaced. The write fails, and leaves nothing behind that a later one
    // would take for the list: what other windows did meanwhile stands.
    {
        const auto shared = home.filePath(QStringLiteral("shared/recent-projects.ini"));
        check(otherWindow(QStringLiteral("add"), shared, project("gone")) && otherWindow(QStringLiteral("add"), shared, project("first")),
              "two projects in the list");
        RecentProjects window(shared);
        const auto held = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(shared).utf16()), GENERIC_READ,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        window.add(project("mine1"));
        check(held != INVALID_HANDLE_VALUE && names(window).value(0) == QStringLiteral("mine1") &&
              is(elsewhere(shared), {QStringLiteral("first"), QStringLiteral("gone")}), "a project is opened while another program reads the list");
        CloseHandle(held);
        check(otherWindow(QStringLiteral("add"), shared, project("theirs")) && otherWindow(QStringLiteral("remove"), shared, project("gone")),
              "another window opens one and removes one");
        window.add(project("mine2"));
        check(is(elsewhere(shared), {QStringLiteral("mine2"), QStringLiteral("mine1"), QStringLiteral("theirs"), QStringLiteral("first")}),
              "with the next change nothing of either window is lost, and what was removed stays removed");
        check(is(names(window), elsewhere(shared)), "this window shows the same");
        check(otherWindow(QStringLiteral("remove"), shared, project("mine1")), "the other window removes one of this one's");
        window.add(project("mine3"));
        check(is(elsewhere(shared), {QStringLiteral("mine3"), QStringLiteral("mine2"), QStringLiteral("theirs"), QStringLiteral("first")}),
              "and that stays removed too");
    }
#endif
    // A window that starts reads the list in its turn: its open file would keep another window's
    // write from taking the file's place.
    {
        const auto own = home.filePath(QStringLiteral("turns/recent-projects.ini"));
        check(otherWindow(QStringLiteral("add"), own, project("first")), "a list");
        QLockFile turn(own + QStringLiteral(".turn"));
        QElapsedTimer clock;
        check(turn.tryLock(0), "another window is writing it");
        clock.start();
        const auto shown = inFile(own);
        const auto waited = clock.elapsed();
        turn.unlock();
        clock.start();
        const auto after = inFile(own);
        std::printf("a window that starts waited %lld ms for its turn, and %lld ms with the turn free\n",
                    static_cast<long long>(waited), static_cast<long long>(clock.elapsed()));
        check(waited >= 300 && waited < 3000 && clock.elapsed() < 300 && is(shown, {QStringLiteral("first")}) && is(after, shown),
              "a window that starts waits for it, not for ever, and has the list either way");
    }

    // A drive that does not answer: the lists ask at each showing, the disk is asked once.
    {
        struct Disk {
            QMutex lock;
            QSemaphore gate;
            std::atomic<int> asked{0};
            std::atomic<bool> there{false};
            QThread* thread = nullptr;
        };
        const auto disk = std::make_shared<Disk>();
        const auto own = home.filePath(QStringLiteral("own.ini"));
        { RecentProjects made(own); made.add(project("gone")); }
        RecentProjects window(own, nullptr, [disk](const QString&) {
            ++disk->asked;
            { QMutexLocker locked(&disk->lock); disk->thread = QThread::currentThread(); }
            disk->gate.acquire();
            return disk->there.load();
        });
        check(await([&] { return disk->asked == 1; }), "whether a project is there is asked as the list is read");
        for (int i = 0; i < 20; ++i)
            window.check();
        (void)await([] { return false; }, 200);
        std::printf("asked %d time(s) for 20 showings of the list\n", disk->asked.load());
        check(disk->asked == 1, "twenty showings of the list ask nothing more while the drive has not answered");
        { QMutexLocker locked(&disk->lock); check(disk->thread && disk->thread != app.thread(), "and not in the window's thread"); }
        const auto found = [&] { return window.entries().value(0).toMap().value(QStringLiteral("found")); };
        check(!found().isValid(), "nothing is said of it yet");
        disk->gate.release();
        check(await([&] { return disk->asked == 2; }) && found() == QVariant(false), "its answer is shown, and it is asked once more");
        // Opened meanwhile, it is there, whatever an answer to the question before says.
        window.add(project("gone"));
        disk->gate.release();
        (void)await([] { return false; }, 200);
        check(found() == QVariant(true) && disk->asked == 2, "an answer older than its opening does not call it gone");
        disk->there = true;
        window.check();
        disk->gate.release();
        check(await([&] { return disk->asked == 3; }), "asked again when the list is shown again");
    }
    // Not for ever: what did not answer lets the next question in after some patience, doubled each time.
    {
        telemetry_client::Turns turns(60);
        check(turns.free() && turns.next() == 1 && !turns.free() && turns.remainingMs() > 0, "a question under way keeps the next one out");
        QThread::msleep(80);
        check(turns.free() && turns.next() == 2 && !turns.free() && turns.remainingMs() > 60, "until its patience is over, and then twice as long");
        check(turns.take(2) && turns.free() && !turns.take(1), "a late answer does not count over a newer one");
        check(turns.next() == 3 && turns.remainingMs() <= 60 && turns.take(3), "answered, the patience is as at first");
    }
    // The program's end does not wait for it.
    {
        const auto own = home.filePath(QStringLiteral("own.ini"));
        QProcess ends;
        QElapsedTimer clock;
        clock.start();
        ends.start(QCoreApplication::applicationFilePath(), {QStringLiteral("hangs"), own});
        const bool ended = ends.waitForFinished(8000) && ends.exitStatus() == QProcess::NormalExit && ends.exitCode() == 0;
        std::printf("a program whose drive does not answer ended after %lld ms\n", static_cast<long long>(clock.elapsed()));
        check(ended, "a program ends while a drive has not answered");
        if (!ended) {
            ends.kill();
            ends.waitForFinished();
        }
    }
    // Nor does an answer that comes as the program goes keep it: Windows ends the threads of a
    // process wherever they are, and Qt waits for ever for a lock that one of them held. What two
    // threads do in one moment is chance, so it is tried many times, and once by its cause.
    for (const auto& [how, times, what] : {std::tuple("late", 60, "a program ends though a drive answers in that moment"),
                                           std::tuple("exits", 1, "after std::exit() a late answer posts nothing to the main thread")}) {
        const auto own = home.filePath(QStringLiteral("own.ini"));
        int badly = 0;
        for (int time = 0; time < times && badly == 0; ++time) {
            QProcess ends;
            ends.start(QCoreApplication::applicationFilePath(), {QString::fromLatin1(how), own});
            const bool ended = ends.waitForFinished(8000);
            badly += !(ended && ends.exitStatus() == QProcess::NormalExit && ends.exitCode() == 0);
            if (!ended) {
                ends.kill();
                ends.waitForFinished();
            }
        }
        check(badly == 0, what);
    }
    std::printf("RecentProjects: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
