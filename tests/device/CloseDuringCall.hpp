// The window closed while a Command, a Service or a Batch is not answered. MIT.
#ifndef TELEMETRY_CLIENT_CLOSE_DURING_CALL_HPP
#define TELEMETRY_CLIENT_CLOSE_DURING_CALL_HPP
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }
bool runCloseDuringCallCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot);
#endif
