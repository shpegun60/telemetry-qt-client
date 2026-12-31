// A recording of finished runs and one that is being written, ten readings a second, by a store of its own. MIT.
#ifndef TELEMETRY_CLIENT_LIVE_RUN_FIXTURE_HPP
#define TELEMETRY_CLIENT_LIVE_RUN_FIXTURE_HPP
#pragma once
#include "MultiHistoryFixture.hpp"
#include <QTimer>
#include <algorithm>

namespace telemetry_client::checks {
struct LiveRunFixture {
    static constexpr int finished = 14, values = 6;
    QString database, run;

    static RecordingContext contextOf(ProjectState& project, int number)
    {
        RecordingContext context;
        context.folder = project.rootPath();
        context.file = QStringLiteral("devices/live/recordings/live.sqlite");
        context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        context.sourceId = QStringLiteral("live");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = 1'763'200'000'000 + number * 3'600'000LL;
        context.monotonicOriginNs = 5'000'000'000;
        auto& session = context.initialSession;
        session.key = 1;
        session.nativeSession = QStringLiteral("native");
        session.admission = QStringLiteral("admission");
        session.fingerprint = QByteArray(8, 'v');
        session.utcMs = context.startedUtcMs;
        session.monotonicNs = context.monotonicOriginNs;
        for (int i = 1; i <= values; ++i)
            session.fields.push_back({quint64(i), QStringLiteral("measure/Signal %1").arg(i, 2, 10, QLatin1Char('0')), RecordedScalar::F32, false});
        return context;
    }
    static bool reaches(RecordingStore& store, RecordingStore::State wanted)
    {
        return waitHistory([&] { return store.progress().state == wanted || store.progress().state == RecordingStore::State::Failed; }) &&
               store.progress().state == wanted;
    }
    static RecordedFrame frameOf(const RecordingContext& context, qint64 session, qint64 number)
    {
        RecordedFrame frame;
        frame.sequence = frame.cycle = number;
        frame.session = session;
        frame.completedNs = context.monotonicOriginNs + number * 100'000'000;
        frame.startedNs = frame.completedNs - 1;
        frame.utcMs = context.startedUtcMs + number * 100;
        frame.count = values;
        for (int i = 0; i < values; ++i) {
            auto& row = frame.rows[std::size_t(i)];
            row.field = quint64(i) + 1;
            row.width = 4;
            const float value = float(number * 10 + i);
            std::memcpy(row.raw.data(), &value, 4);
        }
        return frame;
    }
    bool create(ProjectState& project)
    {
        for (int number = 0; number < finished; ++number) {
            RecordingStore store;
            const auto context = contextOf(project, number);
            if (!store.start(context) || !reaches(store, RecordingStore::State::Recording))
                return false;
            for (int i = 1; i <= 10 + number; ++i)
                if (store.submit(frameOf(context, 1, i)) != RecordingStore::Submission::Queued)
                    return false;
            if (!store.stop() || !reaches(store, RecordingStore::State::Finished))
                return false;
        }
        context_ = contextOf(project, finished);
        run = context_.runId;
        if (!store_.start(context_) || !reaches(store_, RecordingStore::State::Recording))
            return false;
        database = store_.progress().databasePath;
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] { (void)store_.submit(frameOf(context_, session_, ++number_)); });
        timer_.start(100);
        return waitHistory([this] { return store_.progress().committed >= 2; });
    }
    // Stop and Start: another run is written, a row of its own in the lists.
    bool nextRun()
    {
        if (!store_.stop() || !reaches(store_, RecordingStore::State::Finished))
            return false;
        auto next = context_;
        next.runId = run = QUuid::createUuid().toString(QUuid::WithoutBraces);
        next.startedUtcMs += number_ * 100 + 60'000;
        next.initialSession.utcMs = next.startedUtcMs;
        context_ = next;
        number_ = 0;
        session_ = 1;
        return store_.start(context_) && reaches(store_, RecordingStore::State::Recording) &&
               waitHistory([this] { return store_.progress().committed >= 2; });
    }
    // The list of values changed: the run goes on as another session of it. With one value
    // more, another one each time, whose path is before all others.
    bool nextSession(bool more = false)
    {
        auto next = context_.initialSession;
        next.key = ++session_;
        next.reason = QStringLiteral("watchlist");
        next.utcMs += number_ * 100;
        next.monotonicNs += number_ * 100'000'000;
        if (more)
        {
            ++added_;
            next.fields.push_front({quint64(values + added_), QStringLiteral("a/%1").arg(10 - added_), RecordedScalar::F32, false});
        }
        return store_.beginSession(next);
    }
    bool finish()
    {
        timer_.stop();
        return store_.stop() && reaches(store_, RecordingStore::State::Finished);
    }

private:
    RecordingContext context_;
    RecordingStore store_;
    QTimer timer_;
    qint64 number_ = 0, session_ = 1;
    int added_ = 0;
};
} // namespace telemetry_client::checks
#endif
