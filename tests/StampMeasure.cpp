// How far a Watchlist reading's time lies from the device's own (PL-2 a). MIT.
//
// The demo device's waves/Ramp is its clock: Offset + Amplitude * (t mod 60 s)
// / 10, computed when the device answers. Read against the PC's stamps, a
// reading on time sits on one straight line; a stamp taken late sits above it
// by exactly the delay. Two stamps are held against that line: the one every
// reading is plotted at (the reply handled, WatchFrame::completed) and the one
// its request left at (WatchFrame::startedNs). The run watches 16 waves at
// intervalMs, with the Plot showing them or not, and prints one JSON line,
// {"stamps": {...}}: per stamp, how late it was against the line, in ms.
#include "Watchlist.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <mutex>
#include <vector>

namespace ux = telemetry::ux;
namespace {
bool settled(const std::function<bool()>& condition, int ms = 10000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < ms) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return condition();
}

void runFor(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

double at(std::vector<double> values, double p)
{
    if (values.empty())
        return 0;
    std::sort(values.begin(), values.end());
    return values[std::min(values.size() - 1, std::size_t(p * double(values.size() - 1) + 0.5))];
}

struct Reading {
    double value = 0;
    qint64 startedNs = 0, completedNs = 0;
};

// The Ramp's value as the device's time: least squares of each stamp on the
// value, segment by segment between the wraps of the ramp, the residuals
// taken from their median - how late a stamp was, in ms, against the
// readings around it.
QJsonObject lateness(const std::vector<Reading>& readings, qint64 Reading::*stamp)
{
    std::vector<double> late;
    std::size_t begin = 0;
    const auto fit = [&](std::size_t from, std::size_t to) {
        const auto n = double(to - from);
        if (to - from < 8)
            return;
        double sx = 0, sy = 0, sxx = 0, sxy = 0;
        const auto origin = double(readings[from].*stamp);
        for (auto i = from; i < to; ++i) {
            const auto x = readings[i].value, y = (double(readings[i].*stamp) - origin) / 1e6;
            sx += x; sy += y; sxx += x * x; sxy += x * y;
        }
        const auto slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
        const auto offset = (sy - slope * sx) / n;
        for (auto i = from; i < to; ++i)
            late.push_back((double(readings[i].*stamp) - origin) / 1e6 - (offset + slope * readings[i].value));
    };
    for (std::size_t i = 1; i < readings.size(); ++i)
        if (readings[i].value < readings[i - 1].value) { // the ramp wrapped
            fit(begin, i);
            begin = i;
        }
    fit(begin, readings.size());
    const auto median = at(late, 0.5);
    for (auto& value : late)
        value -= median;
    return {{QStringLiteral("readings"), int(late.size())},
            {QStringLiteral("p95Ms"), at(late, 0.95)},
            {QStringLiteral("p99Ms"), at(late, 0.99)},
            {QStringLiteral("maxMs"), late.empty() ? 0.0 : *std::max_element(late.begin(), late.end())},
            {QStringLiteral("earliestMs"), late.empty() ? 0.0 : *std::min_element(late.begin(), late.end())},
            {QStringLiteral("over1Ms"), int(std::count_if(late.begin(), late.end(), [](double v) { return v > 1.0; }))},
            {QStringLiteral("over5Ms"), int(std::count_if(late.begin(), late.end(), [](double v) { return v > 5.0; }))}};
}
} // namespace

bool runStampMeasure(telemetry::integration::qt::ConnectionSession& connection, ux::DynamicConfiguratorProvider& provider,
                     QQuickWindow& window, QObject* root, const QString& host, unsigned short port,
                     const StampMeasure& measure)
{
    QJsonObject out{{QStringLiteral("intervalMs"), measure.intervalMs},
                    {QStringLiteral("seconds"), measure.seconds},
                    {QStringLiteral("plot"), measure.plot}};
    const auto print = [&] {
        QTextStream(stdout) << QJsonDocument(QJsonObject{{QStringLiteral("stamps"), out}}).toJson(QJsonDocument::Compact)
                            << Qt::endl;
    };
    const auto fail = [&](const char* why) {
        out.insert(QStringLiteral("error"), QString::fromLatin1(why));
        out.insert(QStringLiteral("status"), provider.watchStatus());
        print();
        return false;
    };
    if (!connection.connectTcpReference(host, port) || !settled([&] { return connection.ready() && provider.connected(); }))
        return fail("no connection");
    // The Ramp first, then 15 more waves: 16 curves in one read of the list.
    const QStringList paths{
        QStringLiteral("waves/Ramp"),      QStringLiteral("waves/Sine"),      QStringLiteral("waves/SineSlow"),
        QStringLiteral("waves/SineFast"),  QStringLiteral("waves/Harmonic"),  QStringLiteral("waves/Square"),
        QStringLiteral("waves/Saw"),       QStringLiteral("waves/Step"),      QStringLiteral("waves/Noise"),
        QStringLiteral("waves/NoisySine"), QStringLiteral("waves/Burst"),     QStringLiteral("waves/Drift"),
        QStringLiteral("waves/Hold100ms"), QStringLiteral("waves/Hold1s"),    QStringLiteral("waves/SineAliased"),
        QStringLiteral("waves/Counter")};
    // The waves are Watchlist rows either way: the Plot reads what it plots
    // itself only when the Watchlist does not hold it (RD-1a), and this run
    // measures the Watchlist's stamps, with the Plot drawing them or not.
    if (provider.addWatchPaths(paths).value(QStringLiteral("status")).toString() != QStringLiteral("ok"))
        return fail("rows not added");
    if (measure.plot) {
        QVariant shown;
        QMetaObject::invokeMethod(root, "showPanelByName", Q_RETURN_ARG(QVariant, shown), Q_ARG(QVariant, QStringLiteral("plot")));
        if (!shown.toBool())
            return fail("no Plot panel");
        if (provider.plotPaths(paths).value(QStringLiteral("status")).toString() == QStringLiteral("refused"))
            return fail("curves not plotted");
    }
    if (!settled([&] { return provider.watchCount() == int(paths.size()); }, 3000))
        return fail("rows not watched");
    provider.setWatchIntervalMs(measure.intervalMs);
    std::vector<Reading> readings;
    bool collecting = false;
    const auto completions = QObject::connect(&provider, &ux::DynamicConfiguratorProvider::watchCompleted, &window,
                                              [&](const ux::WatchFrame& frame) {
        if (!collecting || frame.phase != ux::WatchCompletionPhase::Current)
            return;
        // The one f64 the list holds is the Ramp; the waves are f32.
        for (int i = 0; i < frame.count && i < int(frame.rows.size()); ++i) {
            const auto& row = frame.rows[std::size_t(i)];
            if (row.value.type.scalar != ux::WatchScalar::F64 || row.value.size != 8)
                continue;
            double value = 0;
            std::memcpy(&value, row.value.bytes.data(), sizeof(value));
            readings.push_back({value, frame.startedNs, frame.completed.monotonicNs});
        }
    });
    int frames = 0;
    const auto swaps = QObject::connect(&window, &QQuickWindow::frameSwapped, &window, [&] { if (collecting) ++frames; });
    // The scene graph's sync, on the render thread with the GUI thread held:
    // where a QQuickPaintedItem paints. And the GUI thread's lag: how late a
    // 5 ms timer fires.
    std::atomic<bool> syncing{false};
    std::mutex syncLock;
    std::vector<double> syncs;
    QElapsedTimer syncClock;
    syncClock.start();
    qint64 syncFrom = 0;
    const auto syncStart = QObject::connect(&window, &QQuickWindow::beforeSynchronizing, &window, [&] {
        syncFrom = syncClock.nsecsElapsed();
    }, Qt::DirectConnection);
    const auto syncEnd = QObject::connect(&window, &QQuickWindow::afterSynchronizing, &window, [&] {
        if (!syncing.load())
            return;
        const std::lock_guard<std::mutex> guard(syncLock);
        syncs.push_back(double(syncClock.nsecsElapsed() - syncFrom) / 1e6);
    }, Qt::DirectConnection);
    std::vector<double> lag;
    QElapsedTimer lagClock;
    qint64 due = 0;
    QTimer probe;
    probe.setTimerType(Qt::PreciseTimer);
    probe.setInterval(5);
    QObject::connect(&probe, &QTimer::timeout, &window, [&] {
        const auto now = lagClock.nsecsElapsed();
        lag.push_back(double(std::max<qint64>(0, now - due)) / 1e6);
        due = now + 5'000'000;
    });
    provider.startWatch();
    if (!provider.watchActive())
        return fail("polling did not start");
    runFor(measure.warmupMs);
    collecting = true;
    syncing = true;
    lagClock.start();
    due = 5'000'000;
    probe.start();
    QElapsedTimer wall;
    wall.start();
    runFor(measure.seconds * 1000);
    // The window as drawn at the end of the run - the curves as the GPU (or the
    // software scene graph) stroked them - for a look.
    if (!measure.screenshot.isEmpty())
        out.insert(QStringLiteral("screenshot"), window.grabWindow().save(measure.screenshot));
    probe.stop();
    collecting = false;
    syncing = false;
    QObject::disconnect(completions);
    QObject::disconnect(swaps);
    QObject::disconnect(syncStart);
    QObject::disconnect(syncEnd);
    {
        const std::lock_guard<std::mutex> guard(syncLock);
        out.insert(QStringLiteral("syncP95Ms"), at(syncs, 0.95));
        out.insert(QStringLiteral("syncMaxMs"), syncs.empty() ? 0.0 : *std::max_element(syncs.begin(), syncs.end()));
        out.insert(QStringLiteral("syncsOver5Ms"), int(std::count_if(syncs.begin(), syncs.end(), [](double v) { return v > 5.0; })));
    }
    out.insert(QStringLiteral("guiLagP99Ms"), at(lag, 0.99));
    out.insert(QStringLiteral("guiLagMaxMs"), lag.empty() ? 0.0 : *std::max_element(lag.begin(), lag.end()));
    out.insert(QStringLiteral("guiLagsOver5Ms"), int(std::count_if(lag.begin(), lag.end(), [](double v) { return v > 5.0; })));
    const auto wallMs = double(wall.elapsed());
    provider.stopWatch();
    settled([&] { return !provider.watchActive(); });
    std::vector<double> periods, roundTrips;
    for (std::size_t i = 0; i < readings.size(); ++i) {
        roundTrips.push_back(double(readings[i].completedNs - readings[i].startedNs) / 1e6);
        if (i > 0)
            periods.push_back(double(readings[i].completedNs - readings[i - 1].completedNs) / 1e6);
    }
    out.insert(QStringLiteral("readsPerSecond"), wallMs > 0 ? double(readings.size()) * 1000.0 / wallMs : 0.0);
    out.insert(QStringLiteral("framesPerSecond"), wallMs > 0 ? frames * 1000.0 / wallMs : 0.0);
    out.insert(QStringLiteral("periodMedianMs"), at(periods, 0.5));
    out.insert(QStringLiteral("roundTripMedianMs"), at(roundTrips, 0.5));
    out.insert(QStringLiteral("roundTripP95Ms"), at(roundTrips, 0.95));
    out.insert(QStringLiteral("roundTripMaxMs"), roundTrips.empty() ? 0.0 : *std::max_element(roundTrips.begin(), roundTrips.end()));
    out.insert(QStringLiteral("completed"), lateness(readings, &Reading::completedNs));
    out.insert(QStringLiteral("started"), lateness(readings, &Reading::startedNs));
    print();
    connection.disconnect();
    settled([&] { return !connection.ready(); });
    return readings.size() > 16;
}
