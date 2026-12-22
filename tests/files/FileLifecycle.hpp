// The lifecycle of a device's files in the real window (FL-1). MIT.
#ifndef TELEMETRY_CLIENT_FILE_LIFECYCLE_HPP
#define TELEMETRY_CLIENT_FILE_LIFECYCLE_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// Starts without a project or a connection; makes a project in `folder` and
// connects the emulated device in this process.
bool runFileLifecycleCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                           const QString& screenshot);
#endif
