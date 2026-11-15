// Native project/window journeys. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_WORKFLOW_HPP
#define TELEMETRY_CLIENT_PROJECT_WORKFLOW_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; struct Options; }
bool runProjectWorkflowCheck(telemetry_client::App&, QQuickWindow&, const QString& folder,
                             const QString& screenshot);
// A project already open elsewhere, given at start: the program makes no main
// window and says why in its own small window. Builds its own App.
bool runProjectStartCheck(telemetry_client::Options options, const QString& folder);
#endif
