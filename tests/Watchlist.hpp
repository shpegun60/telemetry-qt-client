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
bool runWatchlistBatchCheck(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, const QString& host, unsigned short port, bool batch);
