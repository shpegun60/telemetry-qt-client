// Guarded selection in the actual native client window. MIT.
#ifndef TELEMETRY_CLIENT_ENDPOINT_SELECTION_UI_HPP
#define TELEMETRY_CLIENT_ENDPOINT_SELECTION_UI_HPP
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }
bool runEndpointSelectionUiCheck(telemetry_client::App&, QQuickWindow&, const QString& screenshot);
#endif
