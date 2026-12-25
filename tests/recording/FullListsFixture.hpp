// Real recordings of full Watchlists, shared by the Trend's checks. MIT.
#ifndef TELEMETRY_CLIENT_FULL_LISTS_FIXTURE_HPP
#define TELEMETRY_CLIENT_FULL_LISTS_FIXTURE_HPP
#pragma once
#include "MultiHistoryFixture.hpp"
#include <algorithm>

namespace telemetry_client::checks {
// Full Watchlists: a run of 8,192 values whose list then lost one, which began its second session,
// and a newer run of 8,192 - and, the oldest, a run of three values, one of them its own. Each value
// is read cycles times, a second apart; load/V0000 is its run's number and the cycle.
struct FullListsFixture {
    static constexpr int values = 8192;
    QString database, oldest, middle, newest;
    static QString path(int i) { return QStringLiteral("load/V%1").arg(i, 4, 10, QLatin1Char('0')); }
    static QVector<RecordedField> list(int count)
    {
        QVector<RecordedField> fields;
        for (int i = 0; i < count; ++i)
            fields.push_back({quint64(i) + 1, path(i), RecordedScalar::F32, false});
        return fields;
    }
    static bool ready(RecordingStore& store, RecordingStore::State wanted)
    {
        return waitHistory([&] { return store.progress().state == wanted || store.progress().state == RecordingStore::State::Failed; }, 60000) &&
               store.progress().state == wanted;
    }
    bool run(ProjectState& project, int number, const QVector<RecordedField>& fields, const QVector<RecordedField>& then, QString& id)
    {
        RecordingContext context;
        context.folder = project.rootPath();
        context.file = QStringLiteral("devices/wide/recordings/wide.sqlite");
        context.runId = id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        context.sourceId = QStringLiteral("wide");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = 1'763'200'000'000 + number * 3'600'000;
        context.monotonicOriginNs = number * 1'000'000'000LL;
        auto& session = context.initialSession;
        session.key = 1;
        session.nativeSession = QStringLiteral("native");
        session.admission = QStringLiteral("admission");
        session.fingerprint = QByteArray(8, 'w');
        session.utcMs = context.startedUtcMs;
        session.monotonicNs = context.monotonicOriginNs;
        session.fields = fields;
        RecordingStore store;
        if (!store.start(context) || !ready(store, RecordingStore::State::Recording))
            return false;
        database = store.progress().databasePath;
        qint64 sequence = 0;
        int cycle = 0;
        const auto read = [&](qint64 key, const QVector<RecordedField>& list, int cycles) {
            for (const int end = cycle + cycles; cycle < end;) {
                ++cycle;
                for (qsizetype first = 0; first < list.size(); first += 32) {
                    RecordedFrame frame;
                    frame.sequence = ++sequence;
                    frame.session = key;
                    frame.cycle = cycle;
                    frame.completedNs = context.monotonicOriginNs + cycle * 1'000'000'000LL + first;
                    frame.startedNs = frame.completedNs - 1;
                    frame.utcMs = context.startedUtcMs + cycle * 1000;
                    frame.count = quint8(std::min<qsizetype>(32, list.size() - first));
                    for (int i = 0; i < frame.count; ++i) {
                        auto& row = frame.rows[std::size_t(i)];
                        row.field = list[first + i].id;
                        row.width = 4;
                        const float value = float(number * 100 + cycle);
                        std::memcpy(row.raw.data(), &value, 4);
                    }
                    if (!waitHistory([&] { return store.hasCapacity(); }) || store.submit(frame) != RecordingStore::Submission::Queued)
                        return false;
                }
            }
            return true;
        };
        if (!read(1, fields, 2))
            return false;
        if (!then.isEmpty()) {
            auto next = session;
            next.key = 2;
            next.reason = QStringLiteral("watchlist");
            next.utcMs += 2500;
            next.monotonicNs += 2'500'000'000LL;
            next.fields = then;
            if (!store.beginSession(next) || !read(2, then, 3))
                return false;
        }
        return store.stop() && ready(store, RecordingStore::State::Finished);
    }
    bool create(ProjectState& project)
    {
        auto small = list(2);
        small.push_back({9001, QStringLiteral("load/Old"), RecordedScalar::Boolean, false});
        small.back().scalar = RecordedScalar::F32;
        return run(project, 1, small, {}, oldest) && run(project, 2, list(values), list(values - 1), middle) &&
               run(project, 3, list(values), {}, newest);
    }
};
} // namespace telemetry_client::checks
#endif
