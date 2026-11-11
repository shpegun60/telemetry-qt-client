// Explicit checks against the disposable combined-profile Qt emulator. MIT.
#ifndef TELEMETRY_LOCAL_CLIENT_BATCH_HPP
#define TELEMETRY_LOCAL_CLIENT_BATCH_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; }
bool runBatchCheck(telemetry::integration::qt::ConnectionSession& connection,
                   telemetry::ux::DynamicConfiguratorProvider& provider,
                   QQuickWindow& window, const QString& host, unsigned short port,
                   bool expectUnsupported = false);
#endif
