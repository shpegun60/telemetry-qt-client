// Values dragged with the mouse onto the Plot, from the Device tree and from the Watchlist. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runPlotDropsCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
