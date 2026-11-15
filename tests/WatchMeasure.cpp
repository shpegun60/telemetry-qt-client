// The Watchlist measured at 32 to 8192 values against the load profile (WL-6, WL-7). MIT.
#include "Watchlist.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <ctime>
#include <functional>
#include <vector>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace ux = telemetry::ux;
namespace {
bool settle(const std::function<bool()>& condition, int ms = 10000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < ms) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return condition();
}
// Runs the event loop for ms, sleeping while it has nothing to do: a busy
// wait here would be measured as the client's own processor time.
void run(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
// The process's own processor time, user and kernel, in milliseconds.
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
    if (values.empty())
        return 0;
    std::sort(values.begin(), values.end());
    const auto at = std::min(values.size() - 1, std::size_t(p * double(values.size() - 1) + 0.5));
    return values[at];
}
// The paths of n values: scalars only (load00.V00 on), or mixed - whole
// structs and arrays first, then scalars to make up n.
QStringList pathsOf(int n, bool mixed)
{
    QStringList paths;
    int left = n;
    if (mixed) {
        for (int s = 0; s < 16 && left >= 16; ++s, left -= 16)
            paths << QStringLiteral("structs.S%1").arg(s, 2, 10, QLatin1Char('0'));
        for (int a = 0; a < 8 && left >= 64 + 256; ++a, left -= 64)
            paths << QStringLiteral("arrays.A%1").arg(a);
    }
    for (int i = 0; i < left; ++i)
        paths << QStringLiteral("load%1.V%2").arg(i / 64, 2, 10, QLatin1Char('0')).arg(i % 64, 2, 10, QLatin1Char('0'));
    return paths;
}
QQuickItem* itemNamed(QQuickItem* item, const QString& name)
{
    if (!item || item->objectName() == name)
        return item;
    for (auto* child : item->childItems())
        if (auto* found = itemNamed(child, name))
            return found;
    return nullptr;
}
}

bool runWatchMeasure(telemetry::integration::qt::ConnectionSession& connection, ux::DynamicConfiguratorProvider& provider,
                     QQuickWindow& window, const QString& host, unsigned short port, const WatchMeasure& measure)
{
    QJsonObject out{{QStringLiteral("rows"), measure.rows},
                    {QStringLiteral("mixed"), measure.mixed},
                    {QStringLiteral("intervalMs"), measure.intervalMs},
                    {QStringLiteral("seconds"), measure.seconds}};
    const auto fail = [&](const char* why) {
        out.insert(QStringLiteral("error"), QString::fromLatin1(why));
        out.insert(QStringLiteral("status"), provider.watchStatus());
        QTextStream(stdout) << QJsonDocument(QJsonObject{{QStringLiteral("measure"), out}}).toJson(QJsonDocument::Compact)
                            << Qt::endl;
        return false;
    };
    // --cache-buffer: the list's cacheBuffer for this run, to compare it with
    // the panel's own in one build; the value used is always reported.
    auto* list = itemNamed(window.contentItem(), QStringLiteral("watchlistView"));
    if (list && measure.cacheBufferPx >= 0)
        list->setProperty("cacheBuffer", measure.cacheBufferPx);
    out.insert(QStringLiteral("cacheBufferPx"), list ? list->property("cacheBuffer").toInt() : -1);
    if (!connection.connectTcpReference(host, port) || !settle([&] { return connection.ready() && provider.connected(); }))
        return fail("no connection");
    const auto added = provider.addWatchPaths(pathsOf(measure.rows, measure.mixed));
    if (added.value(QStringLiteral("status")).toString() != QStringLiteral("ok") || provider.watchCount() != measure.rows)
        return fail("rows not added");
    provider.setWatchIntervalMs(measure.intervalMs);
    if (provider.watchIntervalMs() != measure.intervalMs)
        return fail("interval refused");
    // A warm-up, then the measured run.
    provider.startWatch();
    if (!provider.watchActive())
        return fail("polling did not start");
    run(measure.warmupMs);
    // --scroll: down through every row and back up, a step each 16 ms, as a
    // brisk drag would; each end reached is a pass.
    auto* view = measure.scroll ? list : nullptr;
    if (measure.scroll && (!view || !view->isVisible() || view->property("contentHeight").toReal() <= view->height()))
        return fail("the Watchlist does not scroll");
    const auto before = provider.watchPace();
    // The GUI thread's lag: how late a 10 ms timer fires; frames swapped.
    std::vector<double> lag;
    QElapsedTimer clock;
    clock.start();
    qint64 due = 10;
    QTimer probe;
    probe.setTimerType(Qt::PreciseTimer);
    probe.setInterval(10);
    QObject::connect(&probe, &QTimer::timeout, &window, [&] {
        const auto now = clock.elapsed();
        lag.push_back(double(std::max<qint64>(0, now - due)));
        due = now + 10;
    });
    int frames = 0;
    const auto swapped = QObject::connect(&window, &QQuickWindow::frameSwapped, &window, [&frames] { ++frames; });
    QTimer scroller;
    scroller.setTimerType(Qt::PreciseTimer);
    scroller.setInterval(16);
    qreal direction = 1;
    int passes = 0;
    QObject::connect(&scroller, &QTimer::timeout, &window, [&] {
        const qreal top = view->property("originY").toReal();
        const qreal bottom = top + view->property("contentHeight").toReal() - view->height();
        qreal y = view->property("contentY").toReal() + direction * measure.scrollStepPx;
        if (y >= bottom || y <= top) {
            y = std::clamp(y, top, bottom);
            direction = -direction;
            ++passes;
        }
        view->setProperty("contentY", y);
    });
    const auto cpuBefore = processorMs();
    QElapsedTimer wall;
    wall.start();
    probe.start();
    if (view)
        scroller.start();
    run(measure.seconds * 1000);
    scroller.stop();
    probe.stop();
    const auto wallMs = double(wall.elapsed());
    const auto cpuMs = processorMs() - cpuBefore;
    QObject::disconnect(swapped);
    const auto after = provider.watchPace();
    provider.stopWatch();
    settle([&] { return !provider.watchActive(); });
    const auto cycles = after.value(QStringLiteral("cycles")).toInt() - before.value(QStringLiteral("cycles")).toInt();
    out.insert(QStringLiteral("cycles"), cycles);
    out.insert(QStringLiteral("cyclesPerSecond"), wallMs > 0 ? cycles * 1000.0 / wallMs : 0.0);
    for (const auto* key : {"readMany", "batch", "fieldRead", "again", "lastCycleMs", "medianCycleMs", "medianPeriodMs",
                            "achievedPeriodMs", "behind"})
        out.insert(QString::fromLatin1(key), QJsonValue::fromVariant(after.value(QString::fromLatin1(key))));
    out.insert(QStringLiteral("skippedTicks"),
               after.value(QStringLiteral("skippedTicks")).toLongLong() - before.value(QStringLiteral("skippedTicks")).toLongLong());
    out.insert(QStringLiteral("clientProcessorMs"), cpuMs);
    out.insert(QStringLiteral("clientProcessorShare"), wallMs > 0 ? cpuMs / wallMs : 0.0);
    out.insert(QStringLiteral("wallMs"), wallMs);
    out.insert(QStringLiteral("frames"), frames);
    out.insert(QStringLiteral("guiLagMedianMs"), percentile(lag, 0.5));
    out.insert(QStringLiteral("guiLagP95Ms"), percentile(lag, 0.95));
    out.insert(QStringLiteral("guiLagMaxMs"), lag.empty() ? 0.0 : *std::max_element(lag.begin(), lag.end()));
    if (view) {
        out.insert(QStringLiteral("scrollStepPx"), measure.scrollStepPx);
        out.insert(QStringLiteral("scrollPasses"), passes);
        out.insert(QStringLiteral("scrollViewHeight"), view->height());
    }
    QTextStream(stdout) << QJsonDocument(QJsonObject{{QStringLiteral("measure"), out}}).toJson(QJsonDocument::Compact)
                        << Qt::endl;
    connection.disconnect();
    settle([&] { return !connection.ready(); });
    return cycles > 0;
}
