// Native workspace checks, isolated from the user's layout and settings. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }
bool runPerspectivesCheck(telemetry_client::App&, QQuickWindow&, const QString& folder,
                          const QString& settingsFile, const QString& screenshot);
bool expectPerspective(telemetry_client::App&, QQuickWindow&, const QString& key, bool fallback = false);
