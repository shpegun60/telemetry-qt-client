// The Log says what happened, to what (LG-1), in the real window. MIT.
#ifndef TELEMETRY_CLIENT_LOG_LINES_CHECK_HPP
#define TELEMETRY_CLIENT_LOG_LINES_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// A project's watched values waiting for a device and their resolution on
// the emulated device, then a Command run, a refused write and a Service
// call, each one line naming its target; and no line's severity taken from
// its words. Needs a project open at start; connects the emulated device.
bool runLogLinesCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                      const QString& screenshot);
#endif
