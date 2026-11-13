// A Resource-only localhost peer exercises the host's files-only connection. MIT.
#ifndef TELEMETRY_CLIENT_FILES_ONLY_CHECK_HPP
#define TELEMETRY_CLIENT_FILES_ONLY_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
bool runFilesOnlyCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                      const QString& screenshot);
#endif
