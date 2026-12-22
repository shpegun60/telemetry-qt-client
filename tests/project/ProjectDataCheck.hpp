// Project data is never lost: restore failures, Save as, Close project, offline Watchlist, closing. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_DATA_CHECK_HPP
#define TELEMETRY_CLIENT_PROJECT_DATA_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
bool runProjectDataCheck(telemetry_client::App&, QQuickWindow&, const QString& folder);
bool runCloseDuringWriteCheck(telemetry_client::App&, QQuickWindow&, const QString& folder);
#endif
