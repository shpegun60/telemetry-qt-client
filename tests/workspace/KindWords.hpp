// NT-1: the kind glyph and the kind word in every window. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runKindWordsCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
