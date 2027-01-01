// Which device it was, at each place that names one that is not there: the ports, Recent, the Trend's runs, what is looked for. MIT.
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }

bool runDevicePlacesCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot);
