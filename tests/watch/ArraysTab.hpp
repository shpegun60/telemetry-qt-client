// The Arrays tab: an array of the device as a picture, from the three row menus, kept in the project. MIT.
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }

bool runArraysCheck(telemetry_client::App&, QQuickWindow&, const QString& folder, const QString& screenshot);
