// Public Session/provider checks against the independent emulator. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; }
bool runWatchlistCheck(telemetry::integration::qt::ConnectionSession& connection,
    telemetry::ux::DynamicConfiguratorProvider& provider, QQuickWindow& window,
    const QString& host, unsigned short port);
