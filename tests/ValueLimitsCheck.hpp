// VL-1: the device's units, ranges and defaults in the client. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runValueLimitsCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
