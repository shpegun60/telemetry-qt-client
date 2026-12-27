// Questions to something that may never answer: a drive that is gone, a share out of reach. MIT.
#ifndef TELEMETRY_CLIENT_ASK_APART_HPP
#define TELEMETRY_CLIENT_ASK_APART_HPP
#pragma once

#include <QtCore/QDeadlineTimer>
#include <QtCore/QFuture>
#include <QtCore/QMutex>
#include <QtCore/QPromise>
#include <QtCore/QThread>
#include <cstdlib>
#include <type_traits>
#include <utility>

namespace telemetry_client {
// The end of the program, for a thread that is late with its answer. Windows ends the other
// threads of a process that goes wherever they are; one that is posting to the main thread then
// holds a lock of Qt's, which waits for it for ever, and the process stays. So once the program
// goes, such a thread posts nothing any more.
class ProgramEnd final {
public:
    // To be called before the thread starts.
    static ProgramEnd& known()
    {
        // Never destroyed: a late thread looks here to the very end.
        static auto& end = *new ProgramEnd;
        return end;
    }
    // What a thread posts to another, or nothing.
    template <class Post>
    bool before(Post post)
    {
        const QMutexLocker locker(&mutex_);
        if (!over_)
            post();
        return !over_;
    }
private:
    ProgramEnd()
    {
        // Runs after the application object is gone or std::exit() was called, and before the
        // threads are ended.
        (void)std::atexit([] {
            auto& end = known();
            const QMutexLocker locker(&end.mutex_);
            end.over_ = true;
        });
    }
    QMutex mutex_;
    bool over_ = false;
};

// The answer of work, from a thread of its own and not of Qt's global pool: nothing else waits
// behind it, and the program does not wait for it at its end. The thread ends by itself, and an
// answer that comes too late finds nobody; so work holds copies only. What is done with the
// answer has a context: then(this, ...).
template <class Work>
QFuture<std::invoke_result_t<Work>> askApart(const QString& name, Work work)
{
    using Promise = QPromise<std::invoke_result_t<Work>>;
    auto& end = ProgramEnd::known();
    Promise promise;
    auto answer = promise.future();
    auto* thread = QThread::create([&end, work = std::move(work), promise = std::move(promise)]() mutable {
        promise.start();
        promise.addResult(work());
        // One that is not kept would be told of as it is destroyed: it stays, with the program gone.
        if (!end.before([&] { promise.finish(); }))
            (void)new Promise(std::move(promise));
    });
    thread->setObjectName(name);
    QObject::connect(thread, &QThread::finished, thread, [&end, thread] {
        end.before([thread] { thread->deleteLater(); });
    }, Qt::DirectConnection);
    thread->start();
    return answer;
}

// One question at a time, so that they do not pile up behind one that is not answered. The next
// is let in after some patience all the same, since what did not answer may do now; each one
// left without an answer doubles it. A late answer counts until a newer one has come.
class Turns final {
public:
    explicit Turns(qint64 patienceMs) : firstMs_(patienceMs), patienceMs_(patienceMs) {}
    bool waiting() const { return asked_ != answered_; }
    bool free() const { return !waiting() || patience_.hasExpired(); }
    qint64 remainingMs() const { return free() ? 0 : patience_.remainingTime(); }
    // The number of the question asked now.
    quint64 next()
    {
        patienceMs_ = waiting() ? 2 * patienceMs_ : firstMs_;
        patience_.setRemainingTime(patienceMs_);
        return ++asked_;
    }
    // Whether the answer to that question counts.
    bool take(quint64 number)
    {
        if (number < answered_)
            return false;
        answered_ = number;
        return true;
    }
private:
    qint64 firstMs_, patienceMs_;
    quint64 asked_ = 0, answered_ = 0; // the last question, the newest answered
    QDeadlineTimer patience_;
};
} // namespace telemetry_client
#endif
