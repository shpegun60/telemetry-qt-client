// What the window says of a filter, a name, a command that is off, a problem's place. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runWindowWordsCheck(telemetry_client::App&, QQuickWindow&, const QString& folder, const QString& screenshot);
