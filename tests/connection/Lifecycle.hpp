// Explicit checks against a disposable peer and a test-only TCP relay. MIT.
#ifndef TELEMETRY_LOCAL_CLIENT_LIFECYCLE_HPP
#define TELEMETRY_LOCAL_CLIENT_LIFECYCLE_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DeviceFilesModel; class DynamicConfiguratorProvider; class QtConnectionBinding; }
bool runPeerLifecycle(telemetry::integration::qt::ConnectionSession& connection,
                      telemetry::ux::QtConnectionBinding& presentation,
                      telemetry::ux::DynamicConfiguratorProvider& provider,
                      telemetry::ux::DeviceFilesModel& files,
                      QQuickWindow& window, const QString& host,
                      unsigned short port, const QString& controlDirectory,
                      bool mixedBatch = false);
#endif
