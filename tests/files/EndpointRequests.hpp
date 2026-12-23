// A decoded file's row leads to the device's endpoint (DV-2, MV-1). MIT.
#pragma once
class QQuickWindow;
namespace telemetry_client { class App; }

bool runEndpointRequestsCheck(telemetry_client::App&, QQuickWindow&);
