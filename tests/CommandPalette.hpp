// The host's command palette, driven through its real window keys. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }
bool runCommandPaletteCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
