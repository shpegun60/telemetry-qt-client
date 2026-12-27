// What is asked before a device's file takes the place of one on this computer (FI-1). MIT.
#ifndef TELEMETRY_CLIENT_FILE_QUESTIONS_HPP
#define TELEMETRY_CLIENT_FILE_QUESTIONS_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// Starts without a project or a connection; makes a project in `folder` and
// connects a device in this process.
bool runFileQuestionsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                           const QString& screenshot);
#endif
