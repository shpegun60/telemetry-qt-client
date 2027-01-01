// The Telemetry Client program: one connection, the reusable UX panels in docks. MIT.
#ifndef TELEMETRY_CLIENT_APP_HPP
#define TELEMETRY_CLIENT_APP_HPP
#pragma once

#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/QmlTypes.hpp>
#include <Telemetry/TelemetryFiles.hpp>
#include <Telemetry/TelemetryLog.hpp>
#include <Telemetry/TelemetrySession.hpp>
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include "connection/ConnectionCloser.hpp"
#include "connection/ConnectionLook.hpp"
#include "connection/ConnectionHistory.hpp"
#include "connection/Methods.hpp"
#include "workspace/ViewSettings.hpp"
#include "workspace/WorkspaceState.hpp"
#include "device/DeviceNaming.hpp"
#include "project/DeviceModelCopy.hpp"
#include "project/ProjectState.hpp"
#include "files/ProjectFilesModel.hpp"
#include "project/ProjectImport.hpp"
#include "project/ProjectCopy.hpp"
#include "project/ProjectPlan.hpp"
#include "project/ProjectPresentation.hpp"
#include "project/RecentProjects.hpp"
#include "program/OwnPrograms.hpp"
#include "program/ProgramMaker.hpp"
#include "program/ProgramMemory.hpp"
#include "program/ProgramNeeds.hpp"
#include "program/ProgramScripts.hpp"
#include "program/ProgramSource.hpp"
#include "device/EndpointSelection.hpp"
#include "recording/WatchRecording.hpp"
#include "recording/ProjectTraces.hpp"
#include "recording/ProjectRecordings.hpp"

#include <QtCore/QPointer>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>
#include <QtQml/QQmlApplicationEngine>
#include <QtQuick/QQuickWindow>
#include <memory>
#include <vector>

namespace telemetry_client {
// The palette may be opened from a floating dock, outside the main QML window.
// Remember that actual keyboard origin without extending either object's life.
class PaletteFocus final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void capture();
    Q_INVOKABLE void restore();
private:
    QPointer<QQuickWindow> window_;
    QPointer<QQuickItem> item_;
};

struct Options {
    // A connection to select at start instead of the last one: a method id and
    // its settings. Selecting never connects; connectAtStart does.
    QString startMethod;
    QVariantMap startSettings;
    bool connectAtStart = false;
    // Empty: memory only. An active project selects its own layout file.
    QString layoutFile;
    // The program saves its layout when the window closes; checks may not.
    bool saveLayoutOnClose = true;
    // Empty: memory only; checks can supply an isolated file.
    QString settingsFile;
    // Empty starts without a project; files are kept only after New/Open.
    // Otherwise the project to open: its .tproj, the folder that holds it, or
    // a project from before the file, which opening converts.
    QString project;
    // The recent projects' INI file (QStandardPaths' AppConfigLocation in the
    // program, a temporary one in the checks); empty keeps them in memory.
    QString recentProjectsFile;
    // What "Your own Qt program" keeps, beside it; empty keeps it in memory.
    QString ownProgramsFile;
    // A check stands in for this computer and for the script that makes a program.
    ProgramComputer programComputer;
    ProgramScripts::Ask programScript;
};

// Owns everything the window shows. Members are declared so that the QML engine
// is destroyed first, before the providers and the connection it refers to.
class App final {
public:
    explicit App(const Options& options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Loads Main.qml; false (with errors()) when the window could not be
    // created, or when the project given at start could not be opened.
    bool load();
    // After load() refused the project given at start: says why in a small
    // window of its own (StartProblem.qml), never an empty main window.
    // Closing it quits. False when there is nothing to show.
    bool showStartProblem();
    QQuickWindow* window() const;
    QObject* root() const;

    telemetry::integration::qt::ConnectionSession& connection() { return connection_; }
    telemetry::ux::QtConnectionBinding& binding() { return binding_; }
    telemetry::ux::DynamicConfiguratorProvider& device() { return *device_; }
    // The workspace's one history (UR-1): the device's Watchlist, Plot and
    // Batch record their steps here; the window's UndoRouter takes them back.
    telemetry::ux::UndoHistory& workspaceHistory() { return workspaceHistory_; }
    EndpointSelection& endpointSelection() { return *endpointSelection_; }
    WatchRecording& watchRecording() { return *watchRecording_; }
    RecordedTraces& recordedTraces() { return *recordedTraces_; }
    HistoryReader& historyReader() { return historyReader_; }
    ProjectRecordings& projectRecordings() { return *projectRecordings_; }
    ConnectionHistory& history() { return history_; }
    ProgramSource& programSource() { return programSource_; }
    ProgramNeeds& programNeeds() { return programNeeds_; }
    ProgramMaker& programMaker() { return programMaker_; }
    OwnPrograms& ownPrograms() { return ownPrograms_; }
    Zoom& zoom() { return zoom_; }
    WorkspaceState& workspaceState() { return *workspace_; }
    ProjectState& project() { return project_; }
    RecentProjects& recentProjects() { return recent_; }
    ProjectFilesModel& projectFiles() { return projectFiles_; }
    ProjectImport& projectImport() { return projectImport_; }
    ProjectCopy& projectCopy() { return projectCopy_; }
    ProjectPlan& projectPlan() { return projectPlan_; }
    ProjectPresentation& projectPresentation() { return *projectPresentation_; }
    QQmlEngine& engine() { return engine_; }
    // The device's files as the library keeps them: its list, the reads and the writes, and what is open in the Viewer.
    telemetry::ux::TelemetryFiles& files() { return *telemetrySession_->files(); }
    telemetry::ux::DeviceFilesModel& deviceFiles() { return *files().list(); }
    telemetry::ux::DeviceFileTransfers& fileTransfers() { return *files().transfers(); }
    telemetry::ux::OpenFiles& openFiles() { return *files().opened(); }
    DeviceModelCopy& deviceModelCopy() { return deviceModelCopy_; }
    telemetry::ux::LogModel& eventLog() { return *log_.lines(); }
    telemetry::ux::ProblemsModel& problems() { return *log_.problems(); }
    // The method with this id, or null when the build has none.
    ConnectionMethod* method(const QString& id) const;
    unsigned warnings() const { return warnings_; }
    const QStringList& errors() const { return errors_; }

private:
    Options options_;
    ProjectState project_;
    RecentProjects recent_;
    // The file and generation Recent last saw: a rename keeps the generation.
    QString recentFile_;
    int recentGeneration_ = 0;
    // Where the workspace and its settings live without a project: memory,
    // or the files a check or --layout-file gave.
    QString noProjectLayout_, noProjectSettings_;
    ProjectFilesModel projectFiles_;
    ProjectImport projectImport_{&project_};
    ProjectCopy projectCopy_{&project_};
    ProjectPlan projectPlan_;
    QString projectPath_;
    telemetry::integration::qt::ConnectionSession connection_;
    ConnectionCloser connectionCloser_{&connection_};
    ConnectionLook connectionLook_{&connection_};
    // Made before the providers that record into it, so it outlives them.
    telemetry::ux::UndoHistory workspaceHistory_;
    telemetry::ux::QtConnectionBinding binding_;
    telemetry::ux::DynamicConfiguratorProvider* device_ = nullptr;
    // The window's one log: what happened, and what is wrong now. The library
    // puts in the connection's problems, the writes, the calls and the Batches
    // of the panels, and the values past their range; the window its own.
    telemetry::ux::TelemetryLog log_;
    // The library's elements that ask for a session (the Arrays tab), over the
    // four above: it opens and closes nothing, and keeps no log of its own. The
    // device's files are its own (files()), and go with it before the connection.
    std::unique_ptr<telemetry::ux::TelemetrySession> telemetrySession_;
    // The Details panel's input decision; it borrows the one existing connection.
    std::unique_ptr<EndpointSelection> endpointSelection_;
    // The one reader of recordings: before its consumers, so it goes after them.
    HistoryReader historyReader_;
    std::unique_ptr<WatchRecording> watchRecording_;
    std::unique_ptr<ProjectTraces> recordedTraces_;
    std::unique_ptr<ProjectRecordings> projectRecordings_;
    // The project's copy of the device's descriptor and Modbus map (MB-1c).
    DeviceModelCopy deviceModelCopy_{&connection_};
    std::unique_ptr<ProjectPresentation> projectPresentation_;
    ConnectionHistory history_;
    DeviceNaming deviceNaming_{&connection_, &history_};
    std::unique_ptr<ConnectedModbusMap> connectedModbusMap_;
    Zoom zoom_;
    ProtocolTerms protocolTerms_;
    ColumnSettings columns_;
    // The ways of reaching a device; they refer to the connection above.
    std::vector<std::unique_ptr<ConnectionMethod>> methods_;
    // "Your own Qt program": they look, ask and read only while its window is open.
    ProgramMemory programMemory_;
    ProgramSource programSource_;
    ProgramNeeds programNeeds_;
    ProgramMaker programMaker_;
    OwnPrograms ownPrograms_;
    unsigned warnings_ = 0;
    QStringList errors_;
    std::unique_ptr<QObject> closeFilter_;
    std::unique_ptr<QObject> dockingMinimum_;
    std::unique_ptr<WorkspaceState> workspace_;
    PaletteFocus paletteFocus_;
    QQmlApplicationEngine engine_;
};

// Process-wide setup before the first window: style, palette, docking frontend.
void prepareApplication();
} // namespace telemetry_client
#endif
