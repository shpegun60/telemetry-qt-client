// Trend's Follow measured: a live recording of N curves, read every 500 ms
// through the production HistoryView and, unless --headless, the production
// HistoryContent in a window. Prints the cost of one refresh - its wall time,
// the GUI thread's busy time, the process's processor time - and, with
// --digest, a hash of a fixed set of reader results on a fixed recording, so
// two builds can be shown to read the same values. Not part of run_all: a
// measurement, not a check. MIT.
//
//   telemetry-history-measure <output dir> [--seconds 20] [--curves 16]
//       [--rate 100] [--backlog 600] [--headless] [--digest]
#include "HistoryView.hpp"
#include "ProjectState.hpp"
#include "RecordingHistory.hpp"
#include "RecordingStore.hpp"
#include "WatchRecording.hpp"
#include <QtCore/QCommandLineParser>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtGui/QGuiApplication>
#include <QtQml/QQmlApplicationEngine>
#include <QtQuick/QQuickWindow>
#include <QtQuickControls2/QQuickStyle>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <optional>
#include <vector>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace telemetry_client;
namespace {
// The GUI thread's busy time: every event it delivers, timed from the outside
// of the outermost delivery, so a nested event loop is not counted twice.
class TimedApplication final : public QGuiApplication {
public:
    using QGuiApplication::QGuiApplication;
    bool notify(QObject* receiver, QEvent* event) override
    {
        if (QThread::currentThread() != thread()) return QGuiApplication::notify(receiver, event);
        if (depth_++ == 0) clock_.start();
        const bool result = QGuiApplication::notify(receiver, event);
        if (--depth_ == 0) busyNs += clock_.nsecsElapsed();
        return result;
    }
    qint64 busyNs = 0;
private:
    int depth_ = 0;
    QElapsedTimer clock_;
};
bool settle(const std::function<bool()>& done, int ms = 60000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
    return done();
}
void run(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
double processorMs()
{
#ifdef Q_OS_WIN
    FILETIME created, exited, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        const auto ticks = [](const FILETIME& t) { return (quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
        return double(ticks(kernel) + ticks(user)) / 10000.0;
    }
#endif
    return double(std::clock()) * 1000.0 / CLOCKS_PER_SEC;
}
double percentile(std::vector<double> values, double p)
{
    if (values.empty()) return 0;
    std::sort(values.begin(), values.end());
    return values[std::min(values.size() - 1, std::size_t(p * double(values.size() - 1) + 0.5))];
}
double mean(const std::vector<double>& values)
{
    double sum = 0;
    for (const auto value : values) sum += value;
    return values.empty() ? 0 : sum / double(values.size());
}

// A recording of `curves` F64 values, one frame of all of them every period.
struct Recording {
    RecordingContext context;
    RecordingStore store;
    QString database;
    qint64 sequence = 0, periodNs = 10000000;
    int curves = 16;
    bool start(ProjectState& project, const QString& name, const QString& runId)
    {
        context.projectRoot = project.rootPath();
        context.relativeDatabase = QStringLiteral("devices/measure/recordings/%1.sqlite").arg(name);
        context.runId = runId;
        context.sourceId = QStringLiteral("measure");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = 1700000000000;
        context.monotonicOriginNs = 1000000000;
        auto& session = context.initialSession;
        session.key = 1;
        session.nativeSession = QStringLiteral("1");
        session.admission = QStringLiteral("1");
        session.fingerprint = QByteArray(8, 'm');
        session.utcMs = context.startedUtcMs;
        session.monotonicNs = context.monotonicOriginNs;
        for (int field = 1; field <= curves; ++field)
            session.fields.append({quint64(field), QStringLiteral("measure"),
                                   QStringLiteral("Signal %1").arg(field, 2, 10, QLatin1Char('0')), RecordedScalar::F64, false});
        if (!store.start(context, {4096, 64 * 1024 * 1024}) ||
            !settle([&] { return store.progress().state != RecordingStore::State::Starting; }) ||
            store.progress().state != RecordingStore::State::Recording) {
            std::fprintf(stderr, "recording did not start: %s\n", qPrintable(store.progress().error));
            return false;
        }
        database = store.progress().databasePath;
        return true;
    }
    // The next frame: a sine per curve, its time on the recording's own clock.
    bool append()
    {
        RecordedFrame frame;
        frame.sequence = frame.cycle = ++sequence;
        frame.session = 1;
        frame.completedNs = context.monotonicOriginNs + sequence * periodNs;
        frame.startedNs = frame.completedNs - 1000;
        frame.utcMs = context.startedUtcMs + sequence * periodNs / 1000000;
        frame.count = quint8(curves);
        for (int i = 0; i < curves; ++i) {
            auto& row = frame.rows[size_t(i)];
            row.field = quint64(i + 1);
            row.width = 8;
            const double value = (i + 1) * std::sin(double(sequence) / (20.0 + i)) + 0.001 * double(sequence % 97);
            quint64 bits;
            std::memcpy(&bits, &value, sizeof(bits));
            for (int b = 0; b < 8; ++b) row.raw[size_t(b)] = quint8(bits >> (8 * b));
        }
        return store.submit(frame) == RecordingStore::Submission::Queued;
    }
    bool backlog(qint64 frames)
    {
        for (qint64 i = 0; i < frames; ++i) {
            if (!store.hasCapacity() && !settle([&] { return store.hasCapacity(); })) return false;
            if (!append()) return false;
        }
        return settle([&] { return store.progress().committed == store.progress().accepted; }, 600000);
    }
    bool finish()
    {
        return store.stop() && settle([&] {
            const auto state = store.progress().state;
            return state == RecordingStore::State::Finished || state == RecordingStore::State::Failed;
        }) && store.progress().state == RecordingStore::State::Finished;
    }
};

// A fixed recording, and a fixed set of queries over it, hashed field by
// field: the same digest from two builds means they read the same results.
void hashText(QCryptographicHash& hash, const QString& text)
{
    hash.addData(text.toUtf8());
    hash.addData(QByteArrayView("\0", 1));
}
void hashNumber(QCryptographicHash& hash, qint64 value) { hashText(hash, QString::number(value)); }
void hashResult(QCryptographicHash& hash, const HistoryResult& result)
{
    hashText(hash, result.error);
    hashNumber(hash, result.truncated); hashNumber(hash, result.cancelled); hashNumber(hash, result.scannedRows);
    hashNumber(hash, result.fromNs); hashNumber(hash, result.throughNs);
    hashNumber(hash, result.next.valid); hashNumber(hash, result.next.monotonicNs);
    hashNumber(hash, result.next.sequence); hashNumber(hash, result.next.ordinal);
    const auto series = [&](const HistorySeries& s) {
        for (const auto& text : {s.runId, s.sourceId, s.sourceConfidence, s.nativeSession, s.admission, s.group, s.name, s.member})
            hashText(hash, text);
        hash.addData(s.fingerprint);
        for (const auto value : {s.session, s.runMonotonicOriginNs, s.firstSampleNs, s.lastSampleNs, qint64(s.hasSamples),
                                 s.field, qint64(s.endpoint), qint64(s.scalar), qint64(s.enumeration), qint64(s.labelsComplete),
                                 qint64(s.width), qint64(s.labels.size())})
            hashNumber(hash, value);
        for (const auto& label : s.labels) { hash.addData(label.raw); hashText(hash, label.name); }
    };
    series(result.series);
    hashNumber(hash, result.seriesList.size());
    for (const auto& s : result.seriesList) series(s);
    hashNumber(hash, result.points.size());
    for (const auto& p : result.points) {
        for (const auto value : {p.key.monotonicNs, p.key.sequence, qint64(p.key.ordinal), qint64(p.key.valid), p.utcMs, p.startedNs,
                                 qint64(p.itemStatus), qint64(p.itemValueStatus), qint64(p.status), qint64(p.dispatch),
                                 qint64(p.endpointStatus), qint64(p.codec), qint64(p.valueStatus), qint64(p.operation),
                                 qint64(p.disposition), qint64(p.gap), qint64(p.breakBefore), qint64(p.boundary),
                                 qint64(p.plot.has_value())})
            hashNumber(hash, value);
        if (p.plot) { quint64 bits; std::memcpy(&bits, &*p.plot, sizeof(bits)); hashNumber(hash, qint64(bits)); }
        hash.addData(p.raw);
    }
}
QString digest(ProjectState& project, int& queries)
{
    Recording fixed;
    fixed.curves = 3;
    fixed.periodNs = 7000000;
    if (!fixed.start(project, QStringLiteral("digest"), QStringLiteral("5f0c9a9e-4f7a-4c55-9d1e-0123456789ab"))) return {};
    for (int i = 0; i < 1500; ++i) {
        if (!fixed.store.hasCapacity() && !settle([&] { return fixed.store.hasCapacity(); })) return {};
        RecordedFrame frame;
        frame.sequence = frame.cycle = ++fixed.sequence;
        frame.session = 1;
        frame.completedNs = fixed.context.monotonicOriginNs + fixed.sequence * fixed.periodNs + (i % 7) * 13;
        frame.startedNs = frame.completedNs - 500;
        frame.utcMs = fixed.context.startedUtcMs + i;
        frame.count = 3;
        for (int f = 0; f < 3; ++f) {
            auto& row = frame.rows[size_t(f)];
            row.field = quint64(f + 1);
            row.width = 8;
            const double value = std::sin(i / (10.0 + f)) * (f + 1) + (i % 101 == 0 ? 50 : 0);
            quint64 bits;
            std::memcpy(&bits, &value, 8);
            for (int b = 0; b < 8; ++b) row.raw[size_t(b)] = quint8(bits >> (8 * b));
        }
        if (i % 250 == 17) { frame.rows[1].width = 0; frame.rows[1].valueStatus = 3; }
        if (i % 400 == 9) { frame.status = 19; frame.disposition = FrameDisposition::Failed; for (auto& row : frame.rows) row.width = 0; }
        if (fixed.store.submit(frame) != RecordingStore::Submission::Queued) return {};
    }
    if (!fixed.finish()) return {};
    RecordingHistory reader;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto read = [&](HistoryRequest request) {
        std::optional<HistoryResult> result;
        QObject context;
        QObject::connect(&reader, &RecordingHistory::finished, &context, [&](HistoryResult value) { result = std::move(value); });
        if (!reader.query(request)) { hashText(hash, reader.error()); return; }
        settle([&] { return result.has_value(); });
        ++queries;
        if (result) hashResult(hash, *result);
    };
    HistoryRequest base;
    base.projectRoot = fixed.context.projectRoot;
    base.relativeDatabase = fixed.context.relativeDatabase;
    base.runId = fixed.context.runId;
    base.session = 1;
    const qint64 origin = fixed.context.monotonicOriginNs, end = origin + 1501 * fixed.periodNs;
    auto catalog = base;
    catalog.mode = HistoryRequest::Mode::Catalog;
    read(catalog);
    for (const qint64 field : {1, 2, 3}) {
        auto request = base;
        request.field = field;
        for (const int buckets : {1, 7, 64, 512, 1024})
            for (const auto& [from, through] : {std::pair{origin, end}, std::pair{origin + 1234567890, origin + 9876543210},
                                                std::pair{origin + 20000000000LL, origin + 20300000000LL}}) {
                request.mode = HistoryRequest::Mode::PlotRange;
                request.buckets = buckets; request.fromNs = from; request.throughNs = through;
                request.maximumPoints = 2048;
                read(request);
            }
        request.mode = HistoryRequest::Mode::LatestPlot;
        request.latestWindowNs = 10000000000LL;
        read(request);
        request.mode = HistoryRequest::Mode::RawRange;
        request.fromNs = origin; request.throughNs = end; request.maximumPoints = 4096; request.after = {};
        for (int page = 0; page < 3; ++page) {
            std::optional<HistoryResult> result;
            QObject context;
            QObject::connect(&reader, &RecordingHistory::finished, &context, [&](HistoryResult value) { result = std::move(value); });
            if (!reader.query(request)) break;
            settle([&] { return result.has_value(); });
            ++queries;
            if (!result) break;
            hashResult(hash, *result);
            if (!result->truncated) break;
            request.after = result->next;
        }
        request.after = {};
        for (const qint64 cursor : {origin, origin + 333333333, origin + 20000000013LL, end + 5}) {
            request.mode = HistoryRequest::Mode::Nearest; request.cursorNs = cursor; read(request);
            request.mode = HistoryRequest::Mode::AtOrBefore; read(request);
        }
    }
    return QString::fromLatin1(hash.result().toHex());
}
} // namespace

int main(int argc, char** argv)
{
    TimedApplication app(argc, argv);
    QCommandLineParser arguments;
    arguments.addPositionalArgument(QStringLiteral("output"), QStringLiteral("Directory for the measured project"));
    arguments.addOption({QStringLiteral("seconds"), QStringLiteral("Measured Follow time"), QStringLiteral("s"), QStringLiteral("20")});
    arguments.addOption({QStringLiteral("curves"), QStringLiteral("Curves on the plot (at most 16)"), QStringLiteral("n"), QStringLiteral("16")});
    arguments.addOption({QStringLiteral("rate"), QStringLiteral("Frames a second, every curve in each"), QStringLiteral("hz"), QStringLiteral("100")});
    arguments.addOption({QStringLiteral("backlog"), QStringLiteral("Seconds recorded before Follow starts"), QStringLiteral("s"), QStringLiteral("600")});
    arguments.addOption({QStringLiteral("headless"), QStringLiteral("HistoryView only, without its window")});
    arguments.addOption({QStringLiteral("digest"), QStringLiteral("Also hash a fixed set of reader results")});
    arguments.process(app);
    const auto output = arguments.positionalArguments().value(0);
    const int seconds = arguments.value(QStringLiteral("seconds")).toInt();
    const int curves = std::clamp(arguments.value(QStringLiteral("curves")).toInt(), 1, 16);
    const int rate = std::clamp(arguments.value(QStringLiteral("rate")).toInt(), 1, 1000);
    const int backlog = std::max(0, arguments.value(QStringLiteral("backlog")).toInt());
    const bool headless = arguments.isSet(QStringLiteral("headless"));
    if (output.isEmpty() || !QDir().mkpath(output)) { std::fprintf(stderr, "an output directory is needed\n"); return 2; }
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    QTemporaryDir folder(QDir(output).filePath(QStringLiteral("history-measure-XXXXXX")));
    ProjectState project;
    if (!folder.isValid() || !project.create(folder.filePath(QStringLiteral("project/project.tproj")))) { std::fprintf(stderr, "no project\n"); return 2; }

    QString digestText;
    int digestQueries = 0;
    if (arguments.isSet(QStringLiteral("digest"))) {
        QElapsedTimer clock;
        clock.start();
        digestText = digest(project, digestQueries);
        std::printf("digest %s over %d queries in %lld ms\n", qPrintable(digestText), digestQueries, clock.elapsed());
        std::fflush(stdout);
        if (digestText.isEmpty()) return 3;
    }

    Recording live;
    live.curves = curves;
    live.periodNs = 1000000000LL / rate;
    QElapsedTimer prepared;
    prepared.start();
    if (!live.start(project, QStringLiteral("live"), QUuid::createUuid().toString(QUuid::WithoutBraces)) ||
        !live.backlog(qint64(backlog) * rate)) { std::fprintf(stderr, "backlog not recorded\n"); return 3; }
    std::printf("backlog: %lld frames x %d curves recorded in %lld ms\n", live.sequence, curves, prepared.elapsed());
    std::fflush(stdout);

    HistoryView view(&project);
    WatchRecording recorder(&project, nullptr, nullptr);
    const auto idle = [&] { return settle([&] { return !view.busy(); }, 1800000) && view.error().isEmpty(); };
    if (!view.open(live.database, live.context.runId) || !idle()) { std::fprintf(stderr, "open: %s\n", qPrintable(view.error())); return 4; }
    // Each added curve reads every curve's whole recorded range again: the
    // last addition is the whole range of all of them.
    double wholeMs = 0;
    for (int field = 1; field <= curves; ++field) {
        int index = -1;
        const auto catalog = view.series();
        for (int i = 0; i < catalog.size(); ++i)
            if (catalog[i].toMap().value(QStringLiteral("field")).toString() == QString::number(field)) index = i;
        QElapsedTimer step;
        step.start();
        if (index < 0 || !(field == 1 ? view.select(index) : view.addSeries(index)) || !idle()) {
            std::fprintf(stderr, "series %d: %s\n", field, qPrintable(view.error()));
            return 4;
        }
        wholeMs = double(step.elapsed());
    }
    std::printf("whole range: %d curves of %lld frames read in %.0f ms\n", curves, live.sequence, wholeMs);
    std::fflush(stdout);
    std::unique_ptr<QQmlApplicationEngine> engine;
    if (!headless) {
        engine = std::make_unique<QQmlApplicationEngine>();
        engine->addImportPath(QStringLiteral("qrc:/"));
        engine->setInitialProperties({{"historyController", QVariant::fromValue(&view)},
                                      {"recordingController", QVariant::fromValue(&recorder)}});
        engine->load(QUrl(QStringLiteral("qrc:/MultiHistoryWindowFixture.qml")));
        auto* window = engine->rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow*>(engine->rootObjects().first());
        if (!window || !settle([&] { return window->isExposed(); })) { std::fprintf(stderr, "no window\n"); return 5; }
        run(1000);
    }

    // The live tail: one frame of every curve each period, as a Watchlist
    // polling at that rate would record.
    QTimer writer;
    writer.setTimerType(Qt::PreciseTimer);
    QElapsedTimer writing;
    qint64 written = 0;
    QObject::connect(&writer, &QTimer::timeout, &app, [&] {
        const qint64 due = writing.elapsed() * rate / 1000;
        while (written < due && live.store.hasCapacity()) { live.append(); ++written; }
    });
    writing.start();
    writer.start(std::max(1, 1000 / rate));

    // One refresh: from the view turning busy - or, when a refresh outlasts
    // the 500 ms tick and the view never goes idle, from the plot before - to
    // the published plot, QML's handling of it included. The live tail
    // changes every refresh, so each one publishes.
    std::vector<double> wall, gui;
    QElapsedTimer clock;
    clock.start();
    qint64 lastEndNs = -1, lastEndBusy = 0, riseNs = -1, riseBusy = 0;
    bool wasBusy = false;
    int refreshes = 0;
    QObject probe;
    QObject::connect(&view, &HistoryView::changed, &probe, [&] {
        const bool busy = view.busy();
        if (busy && !wasBusy) { riseNs = clock.nsecsElapsed(); riseBusy = app.busyNs; }
        wasBusy = busy;
    });
    QObject::connect(&view, &HistoryView::tracesChanged, &probe, [&] {
        const auto startNs = riseNs >= 0 ? riseNs : lastEndNs;
        const auto startBusy = riseNs >= 0 ? riseBusy : lastEndBusy;
        riseNs = -1;
        // Counted once the event carrying the plot to QML has been delivered.
        QTimer::singleShot(0, &probe, [&, startNs, startBusy] {
            const auto endNs = clock.nsecsElapsed();
            if (startNs >= 0) {
                wall.push_back(double(endNs - startNs) / 1e6);
                gui.push_back(double(app.busyNs - startBusy) / 1e6);
                ++refreshes;
            }
            lastEndNs = endNs;
            lastEndBusy = app.busyNs;
        });
    });
    view.setFollow(true);
    run(2000); // the first refreshes read the whole window cold
    wall.clear(); gui.clear(); refreshes = 0;
    lastEndNs = -1; // a refresh still running is not counted from its start
    const auto busyBefore = app.busyNs;
    const auto processorBefore = processorMs();
    QElapsedTimer measured;
    measured.start();
#ifdef TELEMETRY_CLIENT_HISTORY_READER
    auto* history = view.findChild<RecordingHistory*>();
    const auto statisticsBefore = history ? history->reader().statistics() : HistoryReader::Statistics{};
#endif
    run(seconds * 1000);
    const double elapsedMs = double(measured.elapsed());
    const double guiMs = double(app.busyNs - busyBefore) / 1e6;
    const double processor = processorMs() - processorBefore;
    view.setFollow(false);
    writer.stop();
    const auto traces = view.traces();
    qsizetype points = 0;
    for (const auto& trace : traces) points += trace.toMap().value(QStringLiteral("points")).toList().size();

    QJsonObject result{{QStringLiteral("curves"), curves}, {QStringLiteral("rateHz"), rate}, {QStringLiteral("wholeRangeMs"), wholeMs},
                       {QStringLiteral("backlogFrames"), live.sequence - written}, {QStringLiteral("liveFrames"), written},
                       {QStringLiteral("window"), !headless}, {QStringLiteral("seconds"), elapsedMs / 1000},
                       {QStringLiteral("refreshes"), refreshes},
                       {QStringLiteral("pointsPublished"), qint64(points)},
                       {QStringLiteral("refreshWallMsMedian"), percentile(wall, 0.5)},
                       {QStringLiteral("refreshWallMsP95"), percentile(wall, 0.95)},
                       {QStringLiteral("refreshGuiMsMedian"), percentile(gui, 0.5)},
                       {QStringLiteral("refreshGuiMsP95"), percentile(gui, 0.95)},
                       {QStringLiteral("refreshGuiMsMean"), mean(gui)},
                       {QStringLiteral("guiBusyPercent"), 100.0 * guiMs / elapsedMs},
                       {QStringLiteral("processorMsPerRefresh"), refreshes ? processor / refreshes : 0.0},
                       {QStringLiteral("processorPercent"), 100.0 * processor / elapsedMs}};
#ifdef TELEMETRY_CLIENT_HISTORY_READER
    if (history) {
        const auto after = history->reader().statistics();
        result.insert(QStringLiteral("queries"), qint64(after.queries - statisticsBefore.queries));
        result.insert(QStringLiteral("connectionsOpened"), qint64(after.connections - statisticsBefore.connections));
        result.insert(QStringLiteral("schemaChecks"), qint64(after.schemaChecks - statisticsBefore.schemaChecks));
        result.insert(QStringLiteral("threadsStarted"), qint64(after.threads - statisticsBefore.threads));
    }
#endif
    if (!digestText.isEmpty()) result.insert(QStringLiteral("digest"), digestText);
    std::printf("%s\n", QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
    std::printf("Follow, %d curves at %d Hz%s: %d refreshes in %.1f s; a refresh %.1f ms (p95 %.1f) wall, "
                "%.2f ms (p95 %.2f) of the GUI thread, %.1f ms of processor; GUI thread busy %.1f %%, process %.1f %% of a core\n",
                curves, rate, headless ? ", no window" : ", production window", refreshes, elapsedMs / 1000,
                percentile(wall, 0.5), percentile(wall, 0.95), percentile(gui, 0.5), percentile(gui, 0.95),
                refreshes ? processor / refreshes : 0.0, 100.0 * guiMs / elapsedMs, 100.0 * processor / elapsedMs);
    engine.reset();
    if (!live.finish()) return 6;
    return refreshes > 0 ? 0 : 7;
}
