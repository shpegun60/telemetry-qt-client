// The Watchlist's push within the device's largest frame (SUB-1). MIT.
#include "Watchlist.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/WatchValues.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <functional>

namespace ux = telemetry::ux;
namespace {
bool settle(const std::function<bool()>& condition)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return condition();
}
}

// The device runs with --push-frame-bytes: it still names 256 Fields in its
// subscribe.bin, but its largest push holds fewer values, and it refuses a
// watch whose push would not fit. The Watchlist must ask, in row order, for
// exactly those that fit - the rest polled - or the device would push none.
bool runWatchPushFitCheck(telemetry::integration::qt::ConnectionSession& connection,
                          ux::DynamicConfiguratorProvider& provider, const QString& host, unsigned short port,
                          int expected)
{
    unsigned checks = 0;
    const auto check = [&](bool ok, const char* text) {
        ++checks;
        if (!ok)
            QTextStream(stderr) << "Watch push fit check failed: " << text << "; " << provider.watchStatus() << "; "
                                << connection.lastError() << Qt::endl;
        return ok;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    REQUIRE(expected > 0 && expected < 65, "An expected count of pushed rows below 65");
    REQUIRE(connection.connectTcpReference(host, port), "Connect accepted");
    REQUIRE(settle([&] { return connection.ready() && provider.connected(); }), "The device admits");
    // The session reads subscribe.bin after it is admitted.
    REQUIRE(settle([&] { return connection.pushCapability().has_value(); }), "The device's subscribe.bin is read");
    const auto capability = connection.pushCapability();
    REQUIRE(capability && capability->maxItems >= 65 && capability->pushBytes == 182,
            "The device names more Fields than its frame holds");
    QStringList paths{QStringLiteral("measure/Voltage"), QStringLiteral("measure/Current"), QStringLiteral("measure/Power"),
                      QStringLiteral("measure/Counter")};
    for (int i = 1; i <= 61; ++i)
        paths << QStringLiteral("signals/Signal%1").arg(i, 2, 10, QLatin1Char('0'));
    const auto added = provider.addWatchPaths(paths);
    REQUIRE(added.value(QStringLiteral("status")).toString() == QStringLiteral("ok") && provider.watchCount() == 65,
            "65 scalar Fields watched");
    provider.setWatchPushAllowed(true);
    provider.setWatchIntervalMs(100);
    REQUIRE(provider.watchPushOffered(), "The device pushes");
    provider.startWatch();
    REQUIRE(provider.watchActive(), "Polling starts");
    const auto pushed = [&] { return provider.watchPace().value(QStringLiteral("pushed")).toInt(); };
    REQUIRE(settle([&] { return pushed() == expected; }), "As many pushed as the device's frame holds");
    auto* model = provider.watchlist();
    REQUIRE(model && model->rowCount() == 65, "Every row shown");
    const auto marks = [&] {
        for (int row = 0; row < 65; ++row)
            if ((model->index(row, 0).data(ux::WatchlistModel::PushedRole).toInt() == 1) != (row < expected))
                return false;
        return true;
    };
    REQUIRE(marks(), "The first rows pushed, in row order; the rest polled");
    REQUIRE(settle([&] { return provider.watchPace().value(QStringLiteral("values")).toInt() == 65 - expected; }),
            "The rest polled");
    const auto okRows = [&] {
        for (int row = 0; row < 65; ++row)
            if (model->index(row, 0).data(ux::WatchlistModel::StatusRole).toString() != QStringLiteral("Ok"))
                return false;
        return true;
    };
    REQUIRE(settle(okRows), "Every row holds the device's value, pushed or polled");
    REQUIRE(provider.watch()->status().indexOf(QStringLiteral("refused")) < 0,
            "The device took the watch");
    provider.stopWatch();
    REQUIRE(settle([&] { return !provider.watchActive() && pushed() == 0; }), "Stop ends the pushes");
    QTextStream(stdout) << "Watch push fit passed: " << checks << " checks; pushed=" << expected
                        << " polled=" << (65 - expected) << Qt::endl;
    return true;
#undef REQUIRE
}
