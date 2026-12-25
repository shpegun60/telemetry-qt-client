// Closing the window over several things under way at once. MIT.
#ifndef TELEMETRY_CLIENT_CLOSE_TOGETHER_HPP
#define TELEMETRY_CLIENT_CLOSE_TOGETHER_HPP
#pragma once
#include <QtCore/QString>
class QQuickWindow;
namespace telemetry_client { class App; }
bool runCloseTogetherCheck(telemetry_client::App&, QQuickWindow&, const QString& folder, const QString& what);
#endif
