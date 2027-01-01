// Whose map Device > Export Modbus Map saves without a device, and from when it is. MIT.
#ifndef TELEMETRY_CLIENT_KEPT_MAP_CHECK_HPP
#define TELEMETRY_CLIENT_KEPT_MAP_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
bool runKeptMapCheck(telemetry_client::App&, QQuickWindow&, const QString& folder, const QString& screenshot);
#endif
