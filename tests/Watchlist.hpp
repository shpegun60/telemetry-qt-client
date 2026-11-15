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
struct WatchMeasure {
    int rows = 32;
    bool mixed = false;
    int intervalMs = 1000;
    int seconds = 20;
    int warmupMs = 3000;
};
bool runWatchMeasure(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, QQuickWindow& window, const QString& host,
    unsigned short port, const WatchMeasure& measure);
bool runWatchlistBatchCheck(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, const QString& host, unsigned short port, bool batch);
