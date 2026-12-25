// Where a new project would go: said at once as far as no disk is needed, else once the typing
// rests, from a thread of its own; a disk that is slow or does not answer. No window. MIT.
#include "project/ProjectCopy.hpp"
#include "project/ProjectPlan.hpp"
#include "project/ProjectState.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <cstdio>
#include <functional>
#include <memory>

using telemetry_client::ProjectCopy;
using telemetry_client::ProjectPlan;
using telemetry_client::ProjectState;
namespace {
unsigned checks = 0, failures = 0;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::printf("Plan check %u failed: %s\n", checks, message);
    }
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
QString native(const QString& path) { return QDir::toNativeSeparators(path); }
// A disk that notes what it is asked and answers when it is let.
struct Disk {
    QMutex lock;
    QStringList names;
    QList<QThread*> threads;
    QSemaphore gate;
    int asked()
    {
        QMutexLocker locked(&lock);
        return int(names.size());
    }
    QString last()
    {
        QMutexLocker locked(&lock);
        return names.isEmpty() ? QString() : names.last();
    }
};
} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    QCoreApplication app(argc, argv);
    QTemporaryDir fixture;
    if (!fixture.isValid())
        return 2;
    const auto home = QFileInfo(fixture.path()).canonicalFilePath();
    const auto problem = QStringLiteral("problem"), file = QStringLiteral("file"), said = QStringLiteral("said by the disk");

    // The disk itself: the answer is ProjectState's, and for a copy the drive's room besides.
    {
        ProjectState held;
        check(held.create(home + QStringLiteral("/held/held.tproj")), "a folder that holds a project");
        ProjectPlan plan;
        plan.ask(QStringLiteral("rig"), native(home), true, false);
        check(plan.waiting() && plan.answer().value(file) == native(home + QStringLiteral("/rig/rig.tproj")) &&
              !plan.answer().contains(problem), "the file they make is said at once");
        check(await([&] { return !plan.waiting(); }) && plan.answer() == ProjectState::plan(QStringLiteral("rig"), native(home), true) &&
              !plan.answer().contains(QStringLiteral("free")), "and then what the disk says of it");
        plan.ask(QStringLiteral("held"), native(home), true, false);
        check(await([&] { return !plan.waiting(); }) && plan.answer().value(QStringLiteral("openable")) == native(home + QStringLiteral("/held")) &&
              plan.answer().contains(problem), "a project in the way is found and offered");
        plan.ask(QStringLiteral("copy"), native(home), true, true);
        check(await([&] { return !plan.waiting(); }) && plan.answer().value(QStringLiteral("free")).toLongLong() > 0 &&
              plan.answer().value(QStringLiteral("volume")) == ProjectCopy::space(home).value(QStringLiteral("volume")),
              "for a copy the drive and its room are said too");
    }

    const auto disk = std::make_shared<Disk>();
    ProjectPlan plan(nullptr, [disk, said](const ProjectPlan::Question& question) {
        {
            QMutexLocker locked(&disk->lock);
            disk->names << question.name;
            disk->threads << QThread::currentThread();
        }
        disk->gate.acquire();
        auto answer = ProjectState::namedPlan(question.name, question.location, question.newFolder);
        answer.insert(said, question.name);
        return answer;
    });
    const auto type = [&](const QString& name) { plan.ask(name, native(home), true, false); };

    // What needs no disk is said at once, and none is asked.
    type(QStringLiteral("a/b"));
    check(!plan.waiting() && plan.answer().value(problem) == QStringLiteral("Use a name without \\ / : * ? \" < > |."), "a name no file can have");
    plan.ask(QStringLiteral("rig"), QStringLiteral("nowhere"), true, false);
    check(!plan.waiting() && plan.answer().value(problem) == QStringLiteral("Choose a location."), "a location that is no path");
    plan.askNow();
    (void)await([] { return false; }, 2 * ProjectPlan::restMs);
    check(disk->asked() == 0 && !plan.waiting(), "neither asks the disk, Create pressed or not");

    // Typing: one question for a name of twelve letters, when it rests, and not in this thread.
    const QString name = QStringLiteral("Bench at six");
    QElapsedTimer clock;
    qint64 slowest = 0;
    for (int i = 1; i <= name.size(); ++i) {
        clock.start();
        type(name.left(i).trimmed());
        slowest = qMax(slowest, clock.elapsed());
        (void)await([] { return false; }, 40);
    }
    const int whileTyping = disk->asked();
    clock.start();
    check(await([&] { return disk->asked() > 0; }), "the disk is asked");
    const auto rested = clock.elapsed();
    (void)await([] { return false; }, ProjectPlan::restMs + 100);
    std::printf("%d question(s) while twelve letters were typed, %d in all, %lld ms after the last; the slowest letter took %lld ms\n",
                whileTyping, disk->asked(), static_cast<long long>(rested + 40), static_cast<long long>(slowest));
    check(whileTyping == 0 && disk->asked() == 1 && disk->last() == name, "once, for the whole name, when the typing rests");
    check(disk->threads.size() == 1 && disk->threads.first() != app.thread(), "in another thread than the window's");
    check(plan.waiting() && plan.answer().value(file) == native(home + QStringLiteral("/Bench at six/Bench at six.tproj")),
          "meanwhile the file is named");
    disk->gate.release();
    check(await([&] { return !plan.waiting(); }) && plan.answer().value(said) == name, "its answer comes");

    // Create at once: no rest is waited for.
    type(QStringLiteral("now"));
    plan.askNow();
    check(await([&] { return disk->asked() == 2; }, ProjectPlan::restMs / 2) && plan.waiting(), "Create asks at once");
    disk->gate.release();
    check(await([&] { return !plan.waiting(); }) && plan.answer().value(said) == QStringLiteral("now"), "and has its answer");
    (void)await([] { return false; }, 2 * ProjectPlan::restMs);
    check(disk->asked() == 2, "it is not asked a second time when the typing would have rested");
    plan.askNow();
    check(plan.waiting() && plan.answer().value(said) == QStringLiteral("now"), "asked again for the same words, the last answer stays in sight");
    disk->gate.release();
    check(await([&] { return !plan.waiting(); }), "until the new one is there");

    // A share that does not answer: what is typed on is asked in its turn, one question at a time,
    // and an answer to words that are gone is not shown.
    type(QStringLiteral("dead"));
    check(await([&] { return disk->asked() == 4; }), "a location that does not answer is asked for");
    type(QStringLiteral("alive"));
    (void)await([] { return false; }, 2 * ProjectPlan::restMs);
    check(disk->asked() == 4 && plan.waiting(), "the next question waits for it");
    disk->gate.release();
    check(await([&] { return disk->asked() == 5; }, 500) && disk->last() == QStringLiteral("alive") && plan.waiting() &&
          !plan.answer().contains(said), "answered, the next is asked, and the old answer is not taken for its own");
    disk->gate.release();
    check(await([&] { return !plan.waiting(); }) && plan.answer().value(said) == QStringLiteral("alive"), "the new one is");
    type(QStringLiteral("dead for good"));
    check(await([&] { return disk->asked() == 6; }), "another that does not answer");
    type(QStringLiteral("elsewhere"));
    check(await([&] { return disk->asked() == 7; }, 3000) && disk->last() == QStringLiteral("elsewhere"),
          "after a second the next one is asked all the same");
    disk->gate.release(2);
    check(await([&] { return !plan.waiting(); }) && plan.answer().value(said) == QStringLiteral("elsewhere"), "and answered");
    // One still unanswered as the plan goes: nobody waits for it.
    {
        auto gone = std::make_unique<ProjectPlan>(nullptr, [disk](const ProjectPlan::Question&) { disk->gate.acquire(); return QVariantMap(); });
        gone->ask(QStringLiteral("last"), native(home), true, false);
        gone->askNow();
        clock.start();
        gone.reset();
        check(clock.elapsed() < 200, "a plan that goes does not wait for its answer");
        disk->gate.release();
        (void)await([] { return false; }, 100);
    }
    std::printf("ProjectPlan: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
