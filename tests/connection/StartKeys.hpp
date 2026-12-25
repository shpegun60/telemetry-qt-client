// The start card and the connection panel by keyboard, and what they mark. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runStartKeysCheck(telemetry_client::App&, QQuickWindow&, const QString& folder, const QString& screenshot);
