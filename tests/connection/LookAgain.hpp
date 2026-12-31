// A connection that breaks off while its device is recorded is looked for by itself. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }

bool runLookAgainCheck(telemetry_client::App& app, QQuickWindow& window, const QString& artifactRoot, const QString& screenshot);
