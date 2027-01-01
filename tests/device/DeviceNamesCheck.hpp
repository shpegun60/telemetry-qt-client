// A name for a device that keeps none, from the menu to the header. MIT.
#ifndef TELEMETRY_CLIENT_DEVICE_NAMES_CHECK_HPP
#define TELEMETRY_CLIENT_DEVICE_NAMES_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
bool runDeviceNamesCheck(telemetry_client::App&, QQuickWindow&, const QString& folder, const QString& screenshot);
#endif
