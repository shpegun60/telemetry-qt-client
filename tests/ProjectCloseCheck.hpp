// Native close must decide before any KDDW dock is torn down. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_CLOSE_CHECK_HPP
#define TELEMETRY_CLIENT_PROJECT_CLOSE_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
bool runProjectCloseCheck(telemetry_client::App&, QQuickWindow&, const QString& folder);
#endif
