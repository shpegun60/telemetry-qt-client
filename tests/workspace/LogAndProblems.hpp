// Everything a person can do with the Log and with Problems, in the real window. MIT.
#ifndef TELEMETRY_CLIENT_LOG_AND_PROBLEMS_CHECK_HPP
#define TELEMETRY_CLIENT_LOG_AND_PROBLEMS_CHECK_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// The two panels are the library's; this holds them to what the client could
// do when they were its own, point by point: mouse, menus and keys of both, the
// status bar's counts, the docks' titles, the View menu, one log in the window,
// the window's own Undo first, a saved log. Then on the emulated device: what
// each operation, a Batch among them, writes; a failed transfer given up, or
// tried again after the connection has changed. Each line of the output begins
// with the number of its point (doc/ROADMAP.md, SH-1).
bool runLogAndProblemsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                            const QString& screenshot);
#endif
