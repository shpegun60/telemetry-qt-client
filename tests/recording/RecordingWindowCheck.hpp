// Recording through the actual native client window. MIT.
#ifndef TELEMETRY_CLIENT_RECORDING_WINDOW_CHECK_HPP
#define TELEMETRY_CLIENT_RECORDING_WINDOW_CHECK_HPP
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }
bool runRecordingWindowCheck(telemetry_client::App&, QQuickWindow&,
    const QString& artifactRoot, const QString& screenshot);
bool runCloseWhileSavingCheck(telemetry_client::App&, QQuickWindow&, const QString& artifactRoot,
    const QString& screenshot, const QString& ending);
#endif
