// The menus of a tab of the Viewer and of a file of the project, whose tab or row goes while they are open (SC-1). MIT.
#ifndef TELEMETRY_CLIENT_FILE_MENUS_HPP
#define TELEMETRY_CLIENT_FILE_MENUS_HPP
#pragma once
class QQuickWindow;
namespace telemetry_client { class App; }
// Starts with a project open; needs no device.
bool runFileMenusCheck(telemetry_client::App& app, QQuickWindow& window);
#endif
