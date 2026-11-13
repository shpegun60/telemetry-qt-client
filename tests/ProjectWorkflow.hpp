// Native project/window journeys. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_WORKFLOW_HPP
#define TELEMETRY_CLIENT_PROJECT_WORKFLOW_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
bool runProjectWorkflowCheck(telemetry_client::App&, QQuickWindow&, const QString& folder,
                             const QString& screenshot);
#endif
