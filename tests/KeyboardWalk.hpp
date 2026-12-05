// S4-E: the main window walked with Tab and Shift+Tab through its real keys. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }
bool runKeyboardWalkCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
