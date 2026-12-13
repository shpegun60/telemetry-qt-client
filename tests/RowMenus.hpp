// NT-1: one row menu in every window that lists rows. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runRowMenusCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
