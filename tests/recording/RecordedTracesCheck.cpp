// The Trend's recorded runs read into the Plot's traces (TR-2): real
// recordings through the program's one reader, no window and no device. The
// runs and their words, every reading of a short value, the buckets of a long
// one with every reading of a zoomed view merged in, a state's changes, a run
// followed as it is written, and the project's saved Trend - this version's
// and the old one's. MIT.
#include "MultiHistoryFixture.hpp"
#include "project/ProjectState.hpp"
#include "recording/ProjectTraces.hpp"
#include "recording/Recording.hpp"
#include <Telemetry/UX/WatchTraces.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

using namespace telemetry_client;
namespace ux = telemetry::ux;

namespace {
int checkCount = 0, failures = 0, warnings = 0;
#define CHECK(x)                                                                                                      \
    do {                                                                                                              \
        ++checkCount;                                                                                                 \
        if (!(x)) {                                                                                                   \
            ++failures;                                                                                               \
            std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x);                                                      \
        }                                                                                                             \
    } while (false)
void messages(QtMsgType kind, const QMessageLogContext&, const QString& text)
{
    if (kind == QtWarningMsg || kind == QtCriticalMsg || kind == QtFatalMsg)
        ++warnings;
    std::fprintf(stderr, "Qt: %s\n", qPrintable(text));
}
bool waitFor(const std::function<bool()>& done, int timeout = 20000)
{
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < timeout) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return done();
}
bool settled(RecordedTraces& traces)
{
    return waitFor([&] { return !traces.busy() && !traces.loading(); }) && traces.problem().isEmpty();
}
int indexOf(const RecordedTraces& traces, const QString& run, qint64 session)
{
    const auto runs = traces.runs();
    for (int i = 0; i < runs.size(); ++i) {
        const auto row = runs[i].toMap();
        if (row.value(QStringLiteral("runId")).toString() == run && row.value(QStringLiteral("session")).toLongLong() == session)
            return i;
    }
    return -1;
}
const std::deque<ux::TraceReading>* ring(RecordedTraces& traces, const QString& path)
{
    return traces.watchTraces().readings(path);
}
int inRange(const std::deque<ux::TraceReading>& readings, qint64 from, qint64 through)
{
    int count = 0;
    for (const auto& reading : readings)
        count += reading.ns >= from && reading.ns <= through;
    return count;
}

// What RecordedTraces reads of a TraceView: its right edge, and its span or All.
class View final : public QObject {
    Q_OBJECT
    Q_PROPERTY(double rightUtcMs MEMBER rightUtcMs)
    Q_PROPERTY(bool showAll MEMBER showAll)
    Q_PROPERTY(double spanSeconds MEMBER spanSeconds)
public:
    double rightUtcMs = 0, spanSeconds = 60;
    bool showAll = true;
Q_SIGNALS:
    void drawn();
    void viewChanged();
};

// A long run at 1 kHz: a wave, a bool that changes every second and an enum
// that changes every five; kept open for Follow when asked.
struct Long {
    RecordingContext context;
    RecordingStore store;
    QString database;
    qint64 sequence = 0;
    static constexpr qint64 periodNs = 1'000'000;
    bool start(ProjectState& project, const QString& name)
    {
        context.folder = project.rootPath();
        context.file = QStringLiteral("devices/long/recordings/%1.sqlite").arg(name);
        context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        context.sourceId = QStringLiteral("long");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = 1'763'200'000'000;
        context.monotonicOriginNs = 5'000'000'000;
        auto& session = context.initialSession;
        session.key = 1;
        session.nativeSession = QStringLiteral("native");
        session.admission = QStringLiteral("admission");
        session.fingerprint = QByteArray(8, 'l');
        session.utcMs = context.startedUtcMs;
        session.monotonicNs = context.monotonicOriginNs;
        RecordedField wave{1, QStringLiteral("big/Wave"), RecordedScalar::F64, false};
        RecordedField running{2, QStringLiteral("big/Running"), RecordedScalar::Boolean, false};
        RecordedField mode{3, QStringLiteral("big/Mode"), RecordedScalar::U8, true};
        mode.labels = {{QByteArray(1, '\0'), QStringLiteral("Idle")}, {QByteArray(1, '\1'), QStringLiteral("Running")},
                       {QByteArray(1, '\2'), QStringLiteral("Fault")}};
        mode.labelsComplete = true;
        session.fields = {wave, running, mode};
        if (!store.start(context, {4096, 64 * 1024 * 1024}) ||
            !waitFor([&] { return store.progress().state != RecordingStore::State::Starting; }) ||
            store.progress().state != RecordingStore::State::Recording)
            return false;
        database = store.progress().databasePath;
        return true;
    }
    static double wave(qint64 i) { return std::sin(double(i) / 500.0) * 10.0 + double(i % 7) * 0.01; }
    bool append(qint64 frames)
    {
        for (qint64 n = 0; n < frames; ++n) {
            if (!store.hasCapacity() && !waitFor([&] { return store.hasCapacity(); }))
                return false;
            RecordedFrame frame;
            frame.sequence = frame.cycle = ++sequence;
            frame.session = 1;
            frame.completedNs = context.monotonicOriginNs + sequence * periodNs;
            frame.startedNs = frame.completedNs - 1000;
            frame.utcMs = context.startedUtcMs + sequence * periodNs / 1'000'000;
            frame.count = 3;
            const double value = wave(sequence);
            quint64 bits;
            std::memcpy(&bits, &value, sizeof(bits));
            frame.rows[0].field = 1;
            frame.rows[0].width = 8;
            for (int b = 0; b < 8; ++b)
                frame.rows[0].raw[std::size_t(b)] = quint8(bits >> (8 * b));
            frame.rows[1].field = 2;
            frame.rows[1].width = 1;
            frame.rows[1].raw[0] = quint8((sequence / 1000) % 2);
            frame.rows[2].field = 3;
            frame.rows[2].width = 1;
            frame.rows[2].raw[0] = quint8((sequence / 5000) % 3);
            if (store.submit(frame) != RecordingStore::Submission::Queued)
                return false;
        }
        return waitFor([&] { return store.progress().committed == store.progress().accepted; }, 120000);
    }
    bool finish()
    {
        return store.stop() && waitFor([&] {
                   const auto state = store.progress().state;
                   return state == RecordingStore::State::Finished || state == RecordingStore::State::Failed;
               }) &&
               store.progress().state == RecordingStore::State::Finished;
    }
    qint64 ns(qint64 frame) const { return context.monotonicOriginNs + frame * periodNs; }
    double utcMs(qint64 frame) const { return double(context.startedUtcMs) + double(frame * periodNs) / 1e6; }
};

// A short run of one value, a frame a second, written into a file that may
// hold another run: the runs of a recording that start at different times with
// different steady-clock origins, as two sessions of the program do.
struct Mini {
    static bool write(ProjectState& project, const QString& relative, qint64 originNs, qint64 startedUtcMs, double base, QString& runId,
                      QString& database)
    {
        RecordingContext context;
        context.folder = project.rootPath();
        context.file = relative;
        context.runId = runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        context.sourceId = QStringLiteral("pair");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = startedUtcMs;
        context.monotonicOriginNs = originNs;
        auto& session = context.initialSession;
        session.key = 1;
        session.nativeSession = QStringLiteral("native");
        session.admission = QStringLiteral("admission");
        session.fingerprint = QByteArray(8, 'p');
        session.utcMs = startedUtcMs;
        session.monotonicNs = originNs;
        session.fields = {RecordedField{1, QStringLiteral("pair/Wave"), RecordedScalar::F64, false}};
        RecordingStore store;
        if (!store.start(context, {4096, 64 * 1024 * 1024}) ||
            !waitFor([&] { return store.progress().state != RecordingStore::State::Starting; }) ||
            store.progress().state != RecordingStore::State::Recording)
            return false;
        database = store.progress().databasePath;
        for (qint64 i = 1; i <= 10; ++i) {
            RecordedFrame frame;
            frame.sequence = frame.cycle = i;
            frame.session = 1;
            frame.completedNs = originNs + i * 1'000'000'000;
            frame.startedNs = frame.completedNs - 1000;
            frame.utcMs = startedUtcMs + i * 1000;
            frame.count = 1;
            const double value = base + double(i);
            quint64 bits;
            std::memcpy(&bits, &value, sizeof(bits));
            frame.rows[0].field = 1;
            frame.rows[0].width = 8;
            for (int b = 0; b < 8; ++b)
                frame.rows[0].raw[std::size_t(b)] = quint8(bits >> (8 * b));
            if (store.submit(frame) != RecordingStore::Submission::Queued)
                return false;
        }
        return waitFor([&] { return store.progress().committed == store.progress().accepted; }) && store.stop() &&
               waitFor([&] {
                   const auto state = store.progress().state;
                   return state == RecordingStore::State::Finished || state == RecordingStore::State::Failed;
               }) &&
               store.progress().state == RecordingStore::State::Finished;
    }
};
// Full Watchlists: a run of 8,192 values whose list then lost one, which began its second session,
// and a newer run of 8,192 - and, the oldest, a run of three values, one of them its own. Each value
// is read cycles times, a second apart; load/V0000 is its run's number and the cycle.
struct Wide {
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
        return waitFor([&] { return store.progress().state == wanted || store.progress().state == RecordingStore::State::Failed; }, 60000) &&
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
                    if (!waitFor([&] { return store.hasCapacity(); }) || store.submit(frame) != RecordingStore::Submission::Queued)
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
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    qInstallMessageHandler(messages);
    QTemporaryDir folder;
    ProjectState project;
    checks::MultiHistoryFixture multi;
    CHECK(folder.isValid() && project.create(folder.path() + QStringLiteral("/project/project.tproj")));
    CHECK(multi.create(project, QStringLiteral("multi")));
    HistoryReader reader;

    // The runs, newest first, each session its own; the preferred run's newest
    // session chosen; its words.
    {
        ProjectTraces traces(&project, &reader);
        CHECK(!traces.open(folder.path() + QStringLiteral("/elsewhere.sqlite")) && !traces.problem().isEmpty());
        CHECK(traces.open(multi.database, multi.context.runId));
        CHECK(settled(traces));
        CHECK(traces.runs().size() == 3);
        const int second = indexOf(traces, multi.context.runId, 2), first = indexOf(traces, multi.context.runId, 1);
        CHECK(indexOf(traces, multi.otherRun, 1) == 0 && second == 1 && first == 2);
        CHECK(traces.runIndex() == second);
        const auto row = traces.run();
        CHECK(row.value(QStringLiteral("label")).toString().endsWith(QStringLiteral(" · session 2")) &&
              row.value(QStringLiteral("detail")).toString() == QStringLiteral("session 2 · ") + multi.context.runId.left(8) &&
              row.value(QStringLiteral("tooltip")).toString().contains(QStringLiteral("session 2 of 2")) &&
              row.value(QStringLiteral("tooltip")).toString().contains(multi.database) &&
              !row.value(QStringLiteral("recording")).toBool() && !row.value(QStringLiteral("unclean")).toBool());
        // A run with one session has no session in its label.
        CHECK(!traces.runs().first().toMap().value(QStringLiteral("label")).toString().contains(QStringLiteral("session")));
        // The anchor: the run's start on this PC's clock at its origin.
        CHECK(traces.watchTraces().anchor().monotonicNs == multi.context.monotonicOriginNs &&
              traces.watchTraces().anchor().utcMs == multi.context.startedUtcMs);

        // Session 1: its eighteen values, by path.
        CHECK(traces.selectRun(first) && traces.runIndex() == first);
        // In the catalogue's order: by path.
        CHECK(traces.values().size() == 20 && traces.values().first().toMap().value(QStringLiteral("path")).toString() ==
                                                  QStringLiteral("measure/Mode"));
        CHECK(traces.values()[1].toMap().value(QStringLiteral("states")).toBool() &&
              !traces.values()[2].toMap().value(QStringLiteral("states")).toBool());
        CHECK(!traces.add(QStringLiteral("measure/Missing")).isEmpty());
        CHECK(traces.add(QStringLiteral("measure/Signal 01")).isEmpty() && traces.add(QStringLiteral("measure/Signal 02")).isEmpty() &&
              traces.add(QStringLiteral("measure/Signal 03")).isEmpty());
        CHECK(settled(traces));
        const auto* one = ring(traces, QStringLiteral("measure/Signal 01"));
        const auto* two = ring(traces, QStringLiteral("measure/Signal 02"));
        const auto* three = ring(traces, QStringLiteral("measure/Signal 03"));
        CHECK(one && one->size() == 6 && one->front().ns == multi.context.monotonicOriginNs + 1'000'000'000 &&
              one->front().value == 11 && one->back().value == 16);
        // Its unit and range as the recording kept them (CL-3), in the words
        // of the live Plot; a U64's bound in full; nothing where the device
        // declared nothing.
        auto& drawn = traces.watchTraces();
        const auto signal = [](int n) { return QStringLiteral("measure/Signal %1").arg(n, 2, 10, QLatin1Char('0')); };
        CHECK(drawn.unit(signal(1)) == QStringLiteral("V") && drawn.unit(signal(2)) == QStringLiteral("A") &&
              drawn.unit(signal(3)).isEmpty());
        CHECK(drawn.boundsWords(signal(1)) == QStringLiteral("Device's range 0 to 300 V") &&
              drawn.boundsWords(signal(3)) == QStringLiteral("Device's range 0 to 18446744073709551615"));
        CHECK(drawn.beyondWords(signal(2), 28.0) == QStringLiteral("Above the device's range, 0 to 25 A") &&
              drawn.beyondWords(signal(2), 23.0).isEmpty());
        CHECK(drawn.unit(signal(4)).isEmpty() && drawn.bounds(signal(4)).isEmpty());
        // A failed read is a NaN reading: the line breaks there.
        CHECK(two && two->size() == 6 && std::isnan((*two)[2].value) && (*two)[3].value == 26);
        // A U64 past what a double holds exactly is no number.
        CHECK(three && three->size() == 1 && std::isnan(three->front().value));
        // Sixteen at most, in the Trend's words.
        for (int field = 4; field <= 16; ++field)
            CHECK(traces.add(QStringLiteral("measure/Signal %1").arg(field, 2, 10, QLatin1Char('0'))).isEmpty());
        const auto refusal = traces.add(QStringLiteral("measure/Signal 17"));
        CHECK(refusal.startsWith(QStringLiteral("The Trend holds 16 curves.")) && traces.watchTraces().plotted().size() == 16);
        CHECK(settled(traces));
        // Off the Trend: its readings go; the recording is unchanged.
        traces.remove(QStringLiteral("measure/Signal 16"));
        CHECK(waitFor([&] { return ring(traces, QStringLiteral("measure/Signal 16"))->empty(); }));
        // Another run keeps the values it has too; the rest leave.
        CHECK(traces.selectRun(indexOf(traces, multi.otherRun, 1)) && settled(traces));
        CHECK(traces.watchTraces().plotted() == QStringList{QStringLiteral("measure/Signal 01")} &&
              ring(traces, QStringLiteral("measure/Signal 01"))->size() == 1);
        // That run's own range; with every run on one axis, only what the runs
        // agree on: the unit, not the range.
        CHECK(drawn.boundsWords(signal(1)) == QStringLiteral("Device's range 0 to 400 V"));
        CHECK(traces.selectAllRuns() && settled(traces));
        CHECK(drawn.unit(signal(1)) == QStringLiteral("V") && drawn.bounds(signal(1)).isEmpty());
        CHECK(traces.selectRun(indexOf(traces, multi.context.runId, 1)) && settled(traces));
        CHECK(drawn.boundsWords(signal(1)) == QStringLiteral("Device's range 0 to 300 V"));
        traces.closeDatabase();
        CHECK(!traces.hasDatabase() && traces.runs().isEmpty() && traces.watchTraces().plotted().isEmpty());
    }

    // Full Watchlists: every run and session is offered, and its values are read when it is chosen.
    {
        Wide wide;
        CHECK(wide.create(project));
        ProjectTraces traces(&project, &reader);
        QElapsedTimer clock;
        clock.start();
        CHECK(traces.open(wide.database) && settled(traces));
        const auto opened = clock.elapsed();
        CHECK(traces.runs().size() == 4 && traces.allRunsEntry().value(QStringLiteral("runs")).toInt() == 3);
        std::printf("full lists: %d runs and sessions offered, the newest open after %lld ms\n", int(traces.runs().size()),
                    static_cast<long long>(opened));
        const int newest = indexOf(traces, wide.newest, 1), later = indexOf(traces, wide.middle, 2),
                  earlier = indexOf(traces, wide.middle, 1), oldest = indexOf(traces, wide.oldest, 1);
        CHECK(newest == 0 && later == 1 && earlier == 2 && oldest == 3 && traces.runIndex() == newest);
        if (oldest == 3) {
            CHECK(traces.values().size() == Wide::values && !traces.catalogLimited());
            const auto first = Wide::path(0), last = Wide::path(Wide::values - 1);
            const auto readings = [&](const QString& path) {
                std::vector<double> out;
                if (const auto* kept = ring(traces, path))
                    for (const auto& reading : *kept)
                        if (!std::isnan(reading.value))
                            out.push_back(reading.value);
                return out;
            };
            CHECK(traces.add(first).isEmpty() && traces.add(last).isEmpty() && settled(traces));
            CHECK(readings(first) == (std::vector<double>{301, 302}) && readings(last) == readings(first));
            // The same run before its list changed, and after: what is plotted stays where the run has it.
            CHECK(traces.selectRun(later) && traces.runIndex() == later && traces.loading() && settled(traces));
            CHECK(traces.values().size() == Wide::values - 1 && traces.watchTraces().plotted() == QStringList{first} &&
                  readings(first) == (std::vector<double>{203, 204, 205}));
            CHECK(traces.selectRun(earlier) && settled(traces) && traces.values().size() == Wide::values &&
                  readings(first) == (std::vector<double>{201, 202}));
            // Chosen, and another before its values came: the last one is shown.
            traces.closeDatabase();
            CHECK(traces.open(wide.database) && settled(traces));
            CHECK(traces.selectRun(earlier) && traces.selectRun(later) && traces.selectRun(oldest) && !traces.add(first).isEmpty() &&
                  settled(traces) && traces.runIndex() == oldest && traces.values().size() == 3);
            CHECK(traces.add(QStringLiteral("load/Old")).isEmpty() && traces.add(first).isEmpty() && settled(traces) &&
                  readings(first) == (std::vector<double>{101, 102}));
            const auto saved = traces.capture();
            // A value of another run beside it: that run's values are read when they are asked for.
            CHECK(traces.valuesOf(later).isEmpty() && waitFor([&] { return !traces.valuesOf(later).isEmpty(); }) &&
                  traces.valuesOf(later).size() == Wide::values - 1);
            CHECK(traces.addFromRun(later, first).isEmpty() && settled(traces));
            const auto beside = traces.watchTraces().plotted().last();
            CHECK(traces.isOverlay(beside) && readings(beside) == (std::vector<double>{203, 204, 205}));
            // It stays however many other runs are looked at.
            for (const int run : {earlier, newest, later, oldest})
                CHECK(traces.selectRun(run) && settled(traces));
            CHECK(traces.isOverlay(beside) && readings(beside) == (std::vector<double>{203, 204, 205}));
            // Read again, as while a run is written: the run shown keeps its values.
            traces.refresh();
            CHECK(settled(traces) && traces.runIndex() == oldest && traces.values().size() == 3 && traces.runs().size() == 4 &&
                  readings(first) == (std::vector<double>{101, 102}));
            // Every run on one axis: each run's part of the value, the oldest too.
            CHECK(traces.selectRun(newest) && settled(traces) && traces.selectAllRuns() && settled(traces));
            CHECK(waitFor([&] { return readings(first).size() == 9; }) &&
                  readings(first) == (std::vector<double>{101, 102, 201, 202, 203, 204, 205, 301, 302}));
            // Values only older runs have may be missing from the list: it says so.
            CHECK(traces.catalogLimited() && traces.values().size() >= Wide::values);
            const auto across = traces.capture();
            traces.refresh();
            CHECK(settled(traces) && traces.allRuns() && readings(first).size() == 9);
            // Both are found again: the run that is not among the newest, and every run.
            ProjectTraces again(&project, &reader);
            CHECK(again.restore(saved) && settled(again) && again.runIndex() == oldest &&
                  again.watchTraces().plotted() == (QStringList{QStringLiteral("load/Old"), first}));
            CHECK(again.restore(across) && settled(again) && again.allRuns() && again.watchTraces().plotted().contains(first) &&
                  waitFor([&] { return ring(again, first) && ring(again, first)->size() >= 9; }));
        }
        traces.closeDatabase();
    }

    // The saved Trend: this version's round trip, and the old ones read.
    {
        ProjectTraces traces(&project, &reader);
        CHECK(traces.open(multi.database, multi.context.runId) && settled(traces));
        CHECK(traces.selectRun(indexOf(traces, multi.context.runId, 1)));
        CHECK(traces.add(QStringLiteral("measure/Signal 02")).isEmpty() && traces.add(QStringLiteral("measure/Signal 01")).isEmpty());
        CHECK(traces.watchTraces().setAppearance(QStringLiteral("measure/Signal 01"), QStringLiteral("#123456"), 2, -5));
        traces.setFromStart(false);
        CHECK(settled(traces));
        const auto saved = traces.capture();
        CHECK(saved.value(QStringLiteral("version")).toInt() == 4 && saved.value(QStringLiteral("session")).toString() == QStringLiteral("1") &&
              saved.value(QStringLiteral("plotted")).toStringList() ==
                  (QStringList{QStringLiteral("measure/Signal 02"), QStringLiteral("measure/Signal 01")}) &&
              !saved.value(QStringLiteral("fromStart")).toBool());
        ProjectTraces again(&project, &reader);
        CHECK(again.restore(saved) && settled(again));
        CHECK(again.capture() == saved && again.watchTraces().multiplier(QStringLiteral("measure/Signal 01")) == 2 &&
              again.watchTraces().color(QStringLiteral("measure/Signal 01")) == QStringLiteral("#123456") && !again.fromStart());
        CHECK(ring(again, QStringLiteral("measure/Signal 01"))->size() == 6);

        // Version 3: series by Field id, a palette colour, a hidden one, k and b.
        const auto relative = project.relativePath(multi.database);
        const auto entry = [&](int field, const QString& color, bool visible, const QString& k, const QString& b) {
            return QVariantMap{{QStringLiteral("runId"), multi.context.runId}, {QStringLiteral("session"), QStringLiteral("1")},
                               {QStringLiteral("field"), QString::number(field)}, {QStringLiteral("color"), color},
                               {QStringLiteral("visible"), visible}, {QStringLiteral("multiplier"), k}, {QStringLiteral("offset"), b}};
        };
        const QVariantMap old{{QStringLiteral("version"), 3}, {QStringLiteral("database"), relative},
                              {QStringLiteral("runId"), multi.context.runId}, {QStringLiteral("session"), QStringLiteral("1")},
                              {QStringLiteral("field"), QStringLiteral("2")},
                              {QStringLiteral("traces"), QVariantList{entry(2, QStringLiteral("#58a6ff"), true, QStringLiteral("1"), QStringLiteral("0")),
                                                                      entry(1, QStringLiteral("#ABCDEF"), true, QStringLiteral("0.5"), QStringLiteral("3")),
                                                                      entry(4, QStringLiteral("#f3b562"), false, QStringLiteral("1"), QStringLiteral("0"))}}};
        ProjectTraces migrated(&project, &reader);
        CHECK(migrated.restore(old) && settled(migrated));
        CHECK(migrated.runIndex() == indexOf(migrated, multi.context.runId, 1));
        CHECK(migrated.watchTraces().plotted() == (QStringList{QStringLiteral("measure/Signal 02"), QStringLiteral("measure/Signal 01")}));
        CHECK(migrated.watchTraces().color(QStringLiteral("measure/Signal 02")).isEmpty() &&
              migrated.watchTraces().color(QStringLiteral("measure/Signal 01")) == QStringLiteral("#abcdef") &&
              migrated.watchTraces().multiplier(QStringLiteral("measure/Signal 01")) == 0.5 &&
              migrated.watchTraces().offset(QStringLiteral("measure/Signal 01")) == 3);
        CHECK(migrated.capture().value(QStringLiteral("version")).toInt() == 4);
        // Version 1: one series.
        ProjectTraces first(&project, &reader);
        CHECK(first.restore({{QStringLiteral("version"), 1}, {QStringLiteral("database"), relative},
                             {QStringLiteral("runId"), multi.otherRun}, {QStringLiteral("session"), QStringLiteral("1")},
                             {QStringLiteral("field"), QStringLiteral("1")}}) &&
              settled(first));
        CHECK(first.watchTraces().plotted() == QStringList{QStringLiteral("measure/Signal 01")} &&
              first.run().value(QStringLiteral("runId")).toString() == multi.otherRun);
        // Refused: an unknown key, a version past this one, a file not there.
        ProjectTraces refused(&project, &reader);
        CHECK(!refused.restore({{QStringLiteral("version"), 4}, {QStringLiteral("database"), relative}, {QStringLiteral("extra"), 1}}));
        CHECK(!refused.restore({{QStringLiteral("version"), 5}, {QStringLiteral("database"), relative}}));
        CHECK(!refused.restore({{QStringLiteral("version"), 4}, {QStringLiteral("database"), QStringLiteral("devices/multi/recordings/gone.sqlite")}}) &&
              refused.problem().contains(QStringLiteral("gone.sqlite")));
        CHECK(refused.restore({}) && !refused.hasDatabase());
    }

    // A long run: the buckets, a state's changes, every reading of a zoomed
    // view merged in; then followed as it is written.
    Long run;
    CHECK(run.start(project, QStringLiteral("long")));
    constexpr qint64 frames = 100'000;
    CHECK(run.append(frames));
    {
        ProjectTraces traces(&project, &reader);
        View view;
        traces.setView(&view);
        CHECK(traces.open(run.database) && settled(traces));
        CHECK(traces.add(QStringLiteral("big/Wave")).isEmpty() && traces.add(QStringLiteral("big/Running")).isEmpty() &&
              traces.add(QStringLiteral("big/Mode")).isEmpty());
        CHECK(settled(traces));
        auto& kept = traces.watchTraces();
        const auto* wave = ring(traces, QStringLiteral("big/Wave"));
        const auto* running = ring(traces, QStringLiteral("big/Running"));
        const auto* mode = ring(traces, QStringLiteral("big/Mode"));
        // 100,000 readings, past what is read whole: at most four a bucket of 2,048.
        CHECK(wave && wave->size() > 2048 && wave->size() <= 4 * 2048 && wave->front().ns == run.ns(1) &&
              wave->back().ns == run.ns(frames));
        // A state: its changes, each second, and its last reading.
        CHECK(running && running->size() >= 100 && running->size() <= 102 && running->back().ns == run.ns(frames) &&
              kept.categorical(QStringLiteral("big/Running")) && kept.stateText(QStringLiteral("big/Running"), 1.0) == QStringLiteral("true"));
        CHECK(mode && mode->size() >= 20 && mode->size() <= 22 && kept.stateText(QStringLiteral("big/Mode"), 2.0) == QStringLiteral("Fault"));
        // The extremes are kept: the wave's highest reading is in the buckets.
        double high = -1e9;
        for (const auto& reading : *wave)
            high = std::max(high, reading.value);
        double exact = -1e9;
        for (qint64 i = 1; i <= frames; ++i)
            exact = std::max(exact, Long::wave(i));
        CHECK(high == exact);
        // Zoomed to two seconds: every reading there, merged in place of the buckets.
        view.showAll = false;
        view.spanSeconds = 2;
        view.rightUtcMs = run.utcMs(52'000);
        Q_EMIT view.viewChanged();
        CHECK(waitFor([&] {
            const auto* now = ring(traces, QStringLiteral("big/Wave"));
            return now && inRange(*now, run.ns(50'000), run.ns(52'000)) == 2001;
        }));
        CHECK(settled(traces));
        wave = ring(traces, QStringLiteral("big/Wave"));
        CHECK(wave->front().ns == run.ns(1) && wave->back().ns == run.ns(frames));
        for (auto it = wave->begin(); it != wave->end(); ++it)
            if (it->ns >= run.ns(50'000) && it->ns <= run.ns(52'000) && it->value != Long::wave((it->ns - run.context.monotonicOriginNs) / Long::periodNs))
                CHECK(false);
        bool ordered = true;
        for (std::size_t i = 1; i < wave->size(); ++i)
            ordered = ordered && (*wave)[i - 1].ns <= (*wave)[i].ns;
        CHECK(ordered);
        // Out again to All: the buckets alone.
        view.showAll = true;
        view.rightUtcMs = run.utcMs(frames);
        Q_EMIT view.viewChanged();
        CHECK(waitFor([&] { return ring(traces, QStringLiteral("big/Wave"))->size() <= 4 * 2048; }));
        // A view with no reading in it.
        CHECK(!traces.emptyView());

        // Followed while written: the newest readings come twice a second.
        traces.setLiveRunId(run.context.runId);
        CHECK(traces.writing() && traces.run().value(QStringLiteral("recording")).toBool() &&
              traces.run().value(QStringLiteral("title")).toString().endsWith(QStringLiteral("– now · Recording")));
        int refreshes = 0;
        QObject::connect(&traces, &RecordedTraces::refreshed, &traces, [&] { ++refreshes; });
        CHECK(run.append(3000));
        CHECK(waitFor([&] {
            const auto* now = ring(traces, QStringLiteral("big/Wave"));
            return now && now->back().ns == run.ns(frames + 3000);
        }));
        // Told from a turn of the event loop of its own, as every signal of it.
        CHECK(waitFor([&] { return refreshes > 0; }) && inRange(*ring(traces, QStringLiteral("big/Wave")), run.ns(frames + 1), run.ns(frames + 3000)) == 3000);
        CHECK(waitFor([&] { return ring(traces, QStringLiteral("big/Running"))->back().ns == run.ns(frames + 3000); }));
        // Ended: one last read, and the run is no longer written.
        CHECK(run.append(10) && run.finish());
        traces.setLiveRunId({});
        CHECK(!traces.writing() && waitFor([&] { return ring(traces, QStringLiteral("big/Wave"))->back().ns == run.ns(frames + 3010); }));
        CHECK(settled(traces) && !traces.run().value(QStringLiteral("unclean")).toBool());
    }

    // Past a page, within 16,384: the buckets first, then every reading.
    {
        Long mid;
        constexpr qint64 count = 10'000;
        CHECK(mid.start(project, QStringLiteral("mid")) && mid.append(count) && mid.finish());
        ProjectTraces traces(&project, &reader);
        CHECK(traces.open(mid.database) && settled(traces) && traces.add(QStringLiteral("big/Wave")).isEmpty());
        CHECK(waitFor([&] {
            const auto* wave = ring(traces, QStringLiteral("big/Wave"));
            return wave && qint64(wave->size()) == count && !traces.busy();
        }));
        const auto* wave = ring(traces, QStringLiteral("big/Wave"));
        bool exact = wave && qint64(wave->size()) == count;
        for (qint64 i = 0; exact && i < count; ++i)
            exact = (*wave)[std::size_t(i)].ns == mid.ns(i + 1) && (*wave)[std::size_t(i)].value == Long::wave(i + 1);
        CHECK(exact);
    }

    // A short value is read whole at once: one page, every reading.
    {
        ProjectTraces traces(&project, &reader);
        CHECK(traces.open(multi.database, multi.otherRun) && settled(traces));
        traces.setPreferredPaths({QStringLiteral("measure/Signal 01"), QStringLiteral("measure/Missing")});
        CHECK(traces.selectRun(indexOf(traces, multi.context.runId, 1)) && settled(traces));
        // The live Plot's values, those recorded, when a run opens with none.
        CHECK(traces.watchTraces().plotted() == QStringList{QStringLiteral("measure/Signal 01")});
    }

    // From another run: a value of an earlier run drawn beside the run shown,
    // its chip suffixed with the run's start, lined up on the start and at its
    // own time of day.
    {
        constexpr qint64 olderUtc = 1'763'200'000'000, newerUtc = olderUtc + 3'600'000;
        constexpr qint64 olderOrigin = 7'000'000'000, newerOrigin = 2'000'000'000;
        const auto relative = QStringLiteral("devices/pair/recordings/pair.sqlite");
        QString olderRun, newerRun, database;
        CHECK(Mini::write(project, relative, olderOrigin, olderUtc, 100, olderRun, database));
        CHECK(Mini::write(project, relative, newerOrigin, newerUtc, 0, newerRun, database));
        ProjectTraces traces(&project, &reader);
        CHECK(traces.open(database, newerRun) && settled(traces));
        const int newer = indexOf(traces, newerRun, 1), older = indexOf(traces, olderRun, 1);
        CHECK(newer == 0 && older == 1 && traces.runIndex() == newer);
        CHECK(traces.runs()[older].toMap().value(QStringLiteral("any")).toBool());
        CHECK(traces.add(QStringLiteral("pair/Wave")).isEmpty() && settled(traces));
        const auto suffix = QDateTime::fromMSecsSinceEpoch(olderUtc).toString(QStringLiteral("HH:mm"));
        const auto key = QStringLiteral("pair/Wave \u00b7 ") + suffix;
        // Its run's values, the name each has on the Trend; the shown run's are plain.
        const auto others = traces.valuesOf(older);
        CHECK(others.size() == 1 && others.first().toMap().value(QStringLiteral("path")).toString() == QStringLiteral("pair/Wave") &&
              others.first().toMap().value(QStringLiteral("key")).toString() == key &&
              !others.first().toMap().value(QStringLiteral("plotted")).toBool());
        CHECK(traces.valuesOf(newer).first().toMap().value(QStringLiteral("key")).toString() == QStringLiteral("pair/Wave") &&
              traces.valuesOf(newer).first().toMap().value(QStringLiteral("plotted")).toBool());
        CHECK(!traces.addFromRun(99, QStringLiteral("pair/Wave")).isEmpty() && !traces.addFromRun(older, QStringLiteral("pair/Missing")).isEmpty());
        CHECK(traces.addFromRun(older, QStringLiteral("pair/Wave")).isEmpty() && settled(traces));
        CHECK(traces.isOverlay(key) && traces.watchTraces().isPlotted(key) && traces.valuesOf(older).first().toMap().value(QStringLiteral("plotted")).toBool());
        // Added again: nothing more. A colour of its own, from the palette.
        CHECK(traces.addFromRun(older, QStringLiteral("pair/Wave")).isEmpty() && traces.watchTraces().plotted().size() == 2);
        CHECK(traces.watchTraces().colorIndex(key) >= 0 && traces.watchTraces().colorIndex(key) != traces.watchTraces().colorIndex(QStringLiteral("pair/Wave")));
        auto& kept = traces.watchTraces();
        const auto* here = ring(traces, QStringLiteral("pair/Wave"));
        const auto* there = ring(traces, key);
        CHECK(here && there && here->size() == 10 && there->size() == 10 && here->front().value == 1 && there->front().value == 101 &&
              there->back().value == 110);
        // From the start: the same seconds, the run's origins taken off.
        CHECK(!kept.axisFromStart());
        kept.setAxisFromStart(true);
        CHECK(kept.shiftNs(key) == newerOrigin - olderOrigin && kept.shiftNs(QStringLiteral("pair/Wave")) == 0);
        bool lined = here->size() == there->size();
        for (std::size_t i = 0; lined && i < here->size(); ++i)
            lined = (*here)[i].ns == (*there)[i].ns && (*here)[i].ns == newerOrigin + qint64(i + 1) * 1'000'000'000;
        CHECK(lined);
        // At its time of day: an hour before, by the two runs' clocks.
        kept.setAxisFromStart(false);
        const qint64 hour = (newerUtc - olderUtc) * 1'000'000;
        CHECK(kept.shiftNs(key) == newerOrigin - olderOrigin - hour && there->front().ns == newerOrigin + 1'000'000'000 - hour &&
              here->front().ns == newerOrigin + 1'000'000'000);
        CHECK(kept.lastReadUtcMs(key) == double(olderUtc) + 10'000.0 && kept.lastReadUtcMs(QStringLiteral("pair/Wave")) == double(newerUtc) + 10'000.0);
        // Not kept with the project: the saved Trend holds the shown run's values only.
        CHECK(traces.capture().value(QStringLiteral("plotted")).toStringList() == QStringList{QStringLiteral("pair/Wave")} &&
              !traces.capture().value(QStringLiteral("curves")).toMap().contains(key));
        // Another run shown: the overlaid value stays, lined up on the new one.
        CHECK(traces.selectRun(older) && settled(traces));
        CHECK(kept.isPlotted(key) && traces.isOverlay(key) && ring(traces, key)->size() == 10);
        kept.setAxisFromStart(true);
        CHECK(kept.shiftNs(key) == 0 && ring(traces, key)->front().ns == olderOrigin + 1'000'000'000);
        // Off the Trend: its readings and its anchor go.
        traces.remove(key);
        CHECK(waitFor([&] { return !traces.isOverlay(key); }) && !kept.isPlotted(key) && kept.shiftNs(key) == 0 &&
              ring(traces, key)->empty());
        CHECK(traces.valuesOf(newer).first().toMap().value(QStringLiteral("plotted")).toBool() == false);
    }

    // Every run on one axis (TR-4): each run's readings at their time of day
    // on the oldest run's clock, the line broken after each run, the hour
    // between them a pause; kept with the project; one run again on choosing it.
    {
        constexpr qint64 olderUtc = 1'763'300'000'000, newerUtc = olderUtc + 3'600'000;
        constexpr qint64 olderOrigin = 7'000'000'000, newerOrigin = 2'000'000'000;
        const auto relative = QStringLiteral("devices/span/recordings/span.sqlite");
        const auto wavePath = QStringLiteral("pair/Wave");
        QString olderRun, newerRun, database;
        CHECK(Mini::write(project, relative, olderOrigin, olderUtc, 100, olderRun, database));
        CHECK(Mini::write(project, relative, newerOrigin, newerUtc, 0, newerRun, database));
        ProjectTraces traces(&project, &reader);
        CHECK(traces.open(database, newerRun) && settled(traces));
        const int older = indexOf(traces, olderRun, 1);
        CHECK(!traces.allRuns() && traces.allRunsEntry().value(QStringLiteral("runs")).toInt() == 2 &&
              traces.allRunsEntry().value(QStringLiteral("detail")).toString().startsWith(QStringLiteral("2 runs")));
        CHECK(traces.add(wavePath).isEmpty() && settled(traces));
        // Another run's value laid over this one goes: every run is there.
        CHECK(traces.addFromRun(older, wavePath).isEmpty() && settled(traces));
        const auto overlay = traces.watchTraces().plotted().value(1);
        CHECK(traces.isOverlay(overlay));
        traces.setFromStart(true);
        int runChanges = 0;
        QObject::connect(&traces, &RecordedTraces::runChanged, &traces, [&] { ++runChanges; });
        CHECK(traces.selectAllRuns() && traces.allRuns() && !traces.fromStart() && waitFor([&] { return runChanges == 1; }));
        CHECK(!traces.isOverlay(overlay) && traces.watchTraces().plotted() == QStringList{wavePath});
        CHECK(traces.run().value(QStringLiteral("label")).toString() == QStringLiteral("All runs") && traces.values().size() == 1);
        CHECK(!traces.addFromRun(older, wavePath).isEmpty() && traces.watchTraces().plotted() == QStringList{wavePath});
        const auto joinedOnce = [&](RecordedTraces& shown) {
            return waitFor([&] {
                const auto* wave = ring(shown, wavePath);
                return wave && wave->size() == 22 && !shown.busy();
            });
        };
        CHECK(joinedOnce(traces));
        const qint64 hour = (newerUtc - olderUtc) * 1'000'000;
        const auto* wave = ring(traces, wavePath);
        bool joined = wave && wave->size() == 22;
        for (std::size_t i = 0; joined && i < 10; ++i)
            joined = (*wave)[i].ns == olderOrigin + qint64(i + 1) * 1'000'000'000 && (*wave)[i].value == 101 + double(i);
        joined = joined && std::isnan((*wave)[10].value) && (*wave)[10].ns == olderOrigin + 10'000'000'001;
        for (std::size_t i = 0; joined && i < 10; ++i)
            joined = (*wave)[11 + i].ns == olderOrigin + hour + qint64(i + 1) * 1'000'000'000 && (*wave)[11 + i].value == 1 + double(i);
        joined = joined && std::isnan(wave->back().value);
        CHECK(joined);
        // The hour between them: one pause, from the older run's last reading
        // to the newer run's first, the time of day by the older run's clock.
        const auto& pauses = traces.watchTraces().pauses();
        CHECK(pauses.size() == 1 && pauses.front().reason == ux::WatchTraces::PauseReason::NotRecorded &&
              pauses.front().fromNs == olderOrigin + 10'000'000'000 && pauses.front().toNs == olderOrigin + hour + 1'000'000'000);
        CHECK(traces.watchTraces().lastReadUtcMs(wavePath) >= double(newerUtc) + 10'000.0);
        // Kept with the project, the one-run axis choice beside it.
        const auto saved = traces.capture();
        CHECK(saved.value(QStringLiteral("allRuns")).toBool() && saved.value(QStringLiteral("plotted")).toStringList() == QStringList{wavePath} &&
              saved.value(QStringLiteral("fromStart")).toBool());
        // One run again: its own readings, no pause, its axis choice back.
        CHECK(traces.selectRun(indexOf(traces, newerRun, 1)) && settled(traces) && !traces.allRuns() && traces.fromStart());
        CHECK(waitFor([&] { return ring(traces, wavePath) && ring(traces, wavePath)->size() == 10; }) &&
              traces.watchTraces().pauses().empty() && !traces.capture().contains(QStringLiteral("allRuns")));
        // The run whose clock the axis was, chosen from every run: shown alone.
        CHECK(traces.selectAllRuns() && joinedOnce(traces));
        CHECK(traces.selectRun(indexOf(traces, olderRun, 1)) && settled(traces) && !traces.allRuns() &&
              traces.runIndex() == indexOf(traces, olderRun, 1));
        CHECK(waitFor([&] { return ring(traces, wavePath) && ring(traces, wavePath)->size() == 10 && ring(traces, wavePath)->front().value == 101; }));
        // Restored from the project: every run again.
        ProjectTraces again(&project, &reader);
        CHECK(again.restore(saved) && settled(again) && again.allRuns() && joinedOnce(again) && again.watchTraces().pauses().size() == 1);
        // A saved allRuns that is not true or false is not read.
        auto broken = saved;
        broken.insert(QStringLiteral("allRuns"), QStringLiteral("yes"));
        ProjectTraces refused(&project, &reader);
        CHECK(!refused.restore(broken) && !refused.problem().isEmpty());
    }

    CHECK(waitFor([&] { return reader.statistics().queries > 0; }));
    CHECK(warnings == 0);
    std::printf("Recorded traces: %d checks, %d failures, %d warnings\n", checkCount, failures, warnings);
    return failures ? 1 : 0;
}

#include "RecordedTracesCheck.moc"
