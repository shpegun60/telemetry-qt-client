// Public Session/provider checks against the independent emulator. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; }
bool runWatchlistCheck(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, QQuickWindow& window,
    const QString& host, unsigned short port);
// The Watchlist's struct and array Fields read in one Batch where the device
// has it, against the standalone device's --watch-load profile (WL-6).
// The Watchlist measured against the device's --watch-load profile (WL-6):
// rows values (scalars, or mixed: whole structs and arrays first), polled at
// intervalMs for seconds after warmupMs; one JSON line, {"measure": {...}}.
// With scroll, the list also moves through its rows and back for the whole
// measured run, scrollStepPx every 16 ms, so the lag includes making rows.
// cacheBufferPx, when not negative, replaces the list's cacheBuffer.
struct WatchMeasure {
    int rows = 32;
    bool mixed = false;
    int intervalMs = 1000;
    int seconds = 20;
    int warmupMs = 3000;
    bool scroll = false;
    int scrollStepPx = 40;
    int cacheBufferPx = -1;
};
bool runWatchMeasure(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, QQuickWindow& window, const QString& host,
    unsigned short port, const WatchMeasure& measure);
// How late each reading's time stamp is against the demo device's own clock
// (PL-2 a): 16 waves of the rich profile polled at intervalMs for seconds
// after warmupMs, drawn in the Plot or not; one JSON line, {"stamps": {...}}.
struct StampMeasure {
    int intervalMs = 10;
    int seconds = 10;
    int warmupMs = 2000;
    bool plot = true;
    QString screenshot; // the window at the end of the run, when given
};
bool runStampMeasure(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, QQuickWindow& window, QObject* root, const QString& host,
    unsigned short port, const StampMeasure& measure);
bool runWatchlistBatchCheck(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, const QString& host, unsigned short port, bool batch);
// The device runs with --push-frame-bytes: exactly expected rows pushed, in
// row order, the rest polled.
bool runWatchPushFitCheck(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, const QString& host, unsigned short port, int expected);
