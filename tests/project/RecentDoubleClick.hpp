// A double click on a recent project opens it and touches nothing else. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runRecentDoubleClickCheck(telemetry_client::App&, QQuickWindow&, const QString& folder);
