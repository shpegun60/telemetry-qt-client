// Questions to something that may never answer: a drive that is gone, a share out of reach. MIT.
#ifndef TELEMETRY_CLIENT_ASK_APART_HPP
#define TELEMETRY_CLIENT_ASK_APART_HPP
#pragma once

#include <QtCore/QDeadlineTimer>
#include <QtCore/QFuture>
#include <QtCore/QPromise>
#include <QtCore/QThread>
#include <type_traits>
#include <utility>

namespace telemetry_client {
// The answer of work, from a thread of its own and not of Qt's global pool: nothing else waits
// behind it, and the program does not wait for it at its end. The thread ends by itself, and an
// answer that comes too late finds nobody; so work holds copies only.
// SerialMethod's look() for the ports is the same: it takes this one when the two are joined.
template <class Work>
QFuture<std::invoke_result_t<Work>> askApart(const QString& name, Work work)
{
    QPromise<std::invoke_result_t<Work>> promise;
    auto answer = promise.future();
    auto* thread = QThread::create([work = std::move(work), promise = std::move(promise)]() mutable {
        promise.start();
        promise.addResult(work());
        promise.finish();
    });
    thread->setObjectName(name);
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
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
