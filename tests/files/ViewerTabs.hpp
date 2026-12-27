// The Viewer's tabs in the client's window, and what else a person does with files that no other check pressed. MIT.
#ifndef TELEMETRY_CLIENT_VIEWER_TABS_HPP
#define TELEMETRY_CLIENT_VIEWER_TABS_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// Starts without a project or a connection; makes its projects in `folder`,
// opens one that 1.6.0 saved, and connects a device in this process.
bool runViewerTabsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                        const QString& screenshot);
#endif
