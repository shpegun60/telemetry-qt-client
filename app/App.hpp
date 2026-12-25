// The Telemetry Client program: one connection, the reusable UX panels in docks. MIT.
#ifndef TELEMETRY_CLIENT_APP_HPP
#define TELEMETRY_CLIENT_APP_HPP
#pragma once

#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/EventLog.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/ModbusMapFile.hpp>
#include <Telemetry/UX/QmlTypes.hpp>
#include <Telemetry/UX/TelemetryCodecs.hpp>
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/QuietClose.hpp>
#include <Telemetry/UX/SessionProblems.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include "connection/Methods.hpp"
#include "workspace/WorkspaceState.hpp"
#include "project/ProjectState.hpp"
#include "files/ProjectFilesModel.hpp"
#include "project/ProjectImport.hpp"
#include "project/ProjectCopy.hpp"
#include "project/ProjectPlan.hpp"
#include "project/ProjectPresentation.hpp"
#include "project/RecentProjects.hpp"
#include "device/EndpointSelection.hpp"
#include "recording/WatchRecording.hpp"
#include "recording/ProjectTraces.hpp"
#include "recording/ProjectRecordings.hpp"

#include <QtCore/QSettings>
#include <QtCore/QPointer>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <QtQml/QQmlApplicationEngine>
#include <QtQuick/QQuickWindow>
#include <iterator>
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

// Successful connections since the program started: it gives no file to keep
// them in (the checks do), and a project keeps the connection last made with it.
// `recent`: up to 8 entries {method, settings, label, time} this build can use,
// newest first, one per method and label; entries of methods this build lacks
// are kept besides. `last`: the last successful connection {method, settings},
// whatever its method. Nothing here ever connects.
class ConnectionHistory final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList recent READ recent NOTIFY changed)
    Q_PROPERTY(QVariantMap last READ last NOTIFY changed)
public:
    static constexpr int limit = 8;
    // Empty file: memory only, until the user opens a project.
    explicit ConnectionHistory(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ConnectionHistory() override;
    QVariantList recent() const { return recent_; }
    QVariantMap last() const { return last_; }
    // The methods this build has: only their entries count towards `limit`.
    void setKnownMethods(const QStringList& methods);
    Q_INVOKABLE void setStorage(const QString& settingsFile);
    // A connection succeeded; `listed`: whether it goes into `recent` as well.
    // An entry with the same method and label (any case) is replaced.
    Q_INVOKABLE void remember(const QString& method, const QVariantMap& settings, const QString& label, bool listed);
Q_SIGNALS:
    void changed();
private:
    void trim();
    std::unique_ptr<QSettings> store_;
    QStringList known_;
    QVariantList recent_;
    QVariantMap last_;
};

// The window's zoom (View > Zoom in, Zoom out, Reset zoom), kept in the
// program's settings: a percentage of the default type size, in an IDE's steps.
// The type scale's body is the default body times the zoom, and every row,
// control and room derives from it (Telemetry.UX Type), so text and frames
// scale together. The default body is the system font x 10/9, at least 10 pt:
// 13.3 px at 96 dpi, as an IDE's.
class Zoom final : public QObject {
    Q_OBJECT
    Q_PROPERTY(int percent READ percent NOTIFY changed)
    Q_PROPERTY(qreal body READ body NOTIFY changed)
    Q_PROPERTY(bool canZoomIn READ canZoomIn NOTIFY changed)
    Q_PROPERTY(bool canZoomOut READ canZoomOut NOTIFY changed)
public:
    // Below 80 % the caption falls under 9.5 px (the designer).
    static constexpr int steps[] = {80, 90, 100, 110, 125, 150, 175, 200};
    // Empty file: memory only, until the user opens a project.
    explicit Zoom(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~Zoom() override;
    static qreal defaultBody();
    int percent() const { return percent_; }
    qreal body() const { return defaultBody() * percent_ / 100.0; }
    bool canZoomIn() const { return percent_ < steps[std::size(steps) - 1]; }
    bool canZoomOut() const { return percent_ > steps[0]; }
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void reset();
    // The application font at the zoom: before the first window, every item
    // starts at it; the window binds the rest (Main.qml).
    void apply() const;
    Q_INVOKABLE void setStorage(const QString& settingsFile);
Q_SIGNALS:
    void changed();
private:
    void set(int percent);
    std::unique_ptr<QSettings> store_;
    int percent_ = 100;
};

// View > Protocol terms in messages (S4-F): every status the program says
// in plain words also names the protocol's term, "[client Timeout (7)]", for
// a developer. Kept with the zoom in the program's settings; off by default.
// It is Telemetry.UX's Wording switch, which applies to messages made after it.
class ProtocolTerms final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)
public:
    explicit ProtocolTerms(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ProtocolTerms() override;
    bool on() const;
    void setOn(bool on);
    Q_INVOKABLE void setStorage(const QString& settingsFile);
Q_SIGNALS:
    void changed();
private:
    std::unique_ptr<QSettings> store_;
};

// The columns the user arranged in every panel (CO-1, doc/COLUMNS_IN_EVERY_VIEW.md),
// kept beside the zoom: in the project's .telemetry/ui.ini - this computer's
// state, never the .tproj - or in the program's own settings without a
// project. It hands telemetry::ux::ColumnStore what was kept and keeps what
// changes; an empty file keeps them in memory only.
class ColumnSettings final : public QObject {
    Q_OBJECT
public:
    explicit ColumnSettings(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ColumnSettings() override;
    void setStorage(const QString& settingsFile);
private:
    void save();
    std::unique_ptr<QSettings> store_;
    bool loading_ = false;
};

// The project's copy of what a connection read about the device (MB-1c): its
// descriptor and its Modbus map, kept in the project's own folder as
// .telemetry/models/<device>/telemetry/descriptor.bin and modbus.bin, so
// Device > Export Modbus Map works without the device. Never in the device's
// folder under devices/: a file there is the user's copy, with its own state
// and marks. map is that copy read back, answering as the provider does for
// ModbusExportDialog.
// The operator's Disconnect: the shared quiet close of the UX library, so a request on
// the wire is answered before the connection ends and no recovery is owed. A link that
// drops on its own, and the program's exit, do not go through it.
class ConnectionCloser final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool closing READ closing NOTIFY closingChanged)
public:
    explicit ConnectionCloser(telemetry::integration::qt::ConnectionSession* connection, QObject* parent = nullptr)
        : QObject(parent), quiet_(connection)
    {
        connect(&quiet_, &telemetry::ux::QuietClose::closingChanged, this, &ConnectionCloser::closingChanged);
    }
    bool closing() const { return quiet_.closing(); }
    Q_INVOKABLE void close() { quiet_.close(); }
Q_SIGNALS:
    void closingChanged();
private:
    telemetry::ux::QuietClose quiet_;
};

class DeviceModelCopy final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* map READ map CONSTANT)
public:
    explicit DeviceModelCopy(telemetry::integration::qt::ConnectionSession* connection, QObject* parent = nullptr);
    QObject* map() { return &map_; }
    telemetry::ux::ModbusMapFile& file() { return map_; }
    // Writes the connected device's descriptor under the project at
    // projectRoot, in the copy named deviceName, and its Modbus map when the
    // connection has read it (an old copy removed when the device publishes
    // none; left alone while the map is being read or cannot be). An old copy
    // that cannot be read is never removed. Empty when kept; otherwise why not.
    Q_INVOKABLE QString keep(const QString& projectRoot, const QString& deviceName);
    // Points map at the newest kept map under the project at projectRoot;
    // none, or no project, leaves it empty.
    Q_INVOKABLE void findLatest(const QString& projectRoot);
    // Where the copies are kept under a project.
    static QString modelsFolder(const QString& projectRoot);
private:
    telemetry::integration::qt::ConnectionSession* connection_;
    telemetry::ux::ModbusMapFile map_;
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
    telemetry::ux::DeviceFilesModel& deviceFiles() { return files_; }
    telemetry::ux::DeviceFileTransfers& fileTransfers() { return transfers_; }
    telemetry::ux::OpenFiles& openFiles() { return openFiles_; }
    DeviceModelCopy& deviceModelCopy() { return deviceModelCopy_; }
    telemetry::ux::LogModel& eventLog() { return log_; }
    telemetry::ux::ProblemsModel& problems() { return problems_; }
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
    // Made before the providers that record into it, so it outlives them.
    telemetry::ux::UndoHistory workspaceHistory_;
    telemetry::ux::QtConnectionBinding binding_;
    telemetry::ux::DynamicConfiguratorProvider* device_ = nullptr;
    // The Details panel's input decision; it borrows the one existing connection.
    std::unique_ptr<EndpointSelection> endpointSelection_;
    // The one reader of recordings: before its consumers, so it goes after them.
    HistoryReader historyReader_;
    std::unique_ptr<WatchRecording> watchRecording_;
    std::unique_ptr<ProjectTraces> recordedTraces_;
    std::unique_ptr<ProjectRecordings> projectRecordings_;
    // The device's files and their downloads, on the same connection; after it,
    // so they go first and a read still in flight is handed to the session.
    telemetry::ux::DeviceFilesModel files_{&connection_};
    telemetry::ux::DeviceFileTransfers transfers_{&connection_};
    // The files open in the Viewer, each with its content.
    telemetry::ux::OpenFiles openFiles_;
    // The project's copy of the device's descriptor and Modbus map (MB-1c).
    DeviceModelCopy deviceModelCopy_{&connection_};
    std::unique_ptr<ProjectPresentation> projectPresentation_;
    // The Log - every event, newest first - as the Log dock shows it, and
    // Problems - what is wrong now - which tells the Log of each new one.
    telemetry::ux::LogModel log_;
    telemetry::ux::LogFilterModel logShown_{&log_};
    telemetry::ux::ProblemsModel problems_{&log_};
    // The connection's problems: dropped, files only, identity.
    telemetry::ux::SessionProblems sessionProblems_{&connection_, &problems_};
    ConnectionHistory history_;
    Zoom zoom_;
    ProtocolTerms protocolTerms_;
    ColumnSettings columns_;
    // The ways of reaching a device; they refer to the connection above.
    std::vector<std::unique_ptr<ConnectionMethod>> methods_;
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
