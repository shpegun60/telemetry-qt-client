# The program: its window and setup (a library shared with the checks) and the
# executable the user runs.
# Connection methods: each in its own directory under methods/, listed once in
# methods/Methods.cpp (doc/CONNECTION_METHODS.md).
set(client_methods_sources
    methods/ConnectionMethod.cpp methods/ConnectionMethod.hpp
    methods/Methods.cpp methods/Methods.hpp
    methods/tcp/TcpMethod.cpp methods/tcp/TcpMethod.hpp)
set(client_methods_qml methods/tcp/TcpSettings.qml)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    list(APPEND client_methods_sources
        methods/emulated/EmulatedDeviceMethod.cpp methods/emulated/EmulatedDeviceMethod.hpp)
    list(APPEND client_methods_qml methods/emulated/EmulatedDeviceWindow.qml)
endif()

set(client_app_sources
    App.cpp App.hpp
    LocalPath.cpp LocalPath.hpp
    WorkspaceState.cpp WorkspaceState.hpp
    ProjectState.cpp ProjectState.hpp
    ProjectMigration.cpp ProjectMigration.hpp
    ProjectFilesModel.cpp ProjectFilesModel.hpp
    ProjectImport.cpp ProjectImport.hpp
    ProjectCopy.cpp ProjectCopy.hpp
    ProjectPresentation.cpp ProjectPresentation.hpp
    RecentProjects.cpp RecentProjects.hpp
    EndpointSelection.cpp EndpointSelection.hpp
    RecordingStore.cpp RecordingStore.hpp
    WatchRecording.cpp WatchRecording.hpp
    RecordingHistory.cpp RecordingHistory.hpp
    RecordedTraces.cpp RecordedTraces.hpp
    ProjectRecordings.cpp ProjectRecordings.hpp
    ${client_methods_sources})
set(client_module_qml
    qml/Main.qml
    qml/WatchDock.qml
    qml/TreeDock.qml
    qml/PlotDock.qml
    qml/ExtraPlotDock.qml
    qml/TrendDock.qml
    qml/DetailsDock.qml
    qml/BatchDock.qml
    qml/OwnPanelDock.qml
    qml/LogDock.qml
    qml/FilesDock.qml
    qml/ProblemsDock.qml
    qml/TransfersDock.qml
    qml/WorkspaceViews.qml
    qml/WorkspaceActions.qml
    qml/CommandPalette.qml
    qml/AppMenuBar.qml
    qml/AboutDialog.qml
    qml/TrendContent.qml
    qml/DockTitleBar.qml
    qml/DockTabBar.qml
    qml/FilesExplorer.qml
    qml/ExplorerSection.qml
    qml/ProjectExplorer.qml
    qml/ProjectSettings.qml
    qml/NewProjectDialog.qml
    qml/StartProblem.qml
    qml/RecentProjectRows.qml
    qml/EndpointDiscardDialog.qml
    qml/HistoryContent.qml
    qml/TrendRunPicker.qml
    qml/TrendAddValue.qml
    qml/StatusBar.qml
    qml/StatusProblems.qml
    qml/LogPanel.qml
    qml/ProjectProblems.qml
    qml/RangeProblems.qml
    qml/ProblemsPanel.qml
    qml/PollingChip.qml
    qml/WriteToDevice.qml
    qml/ReplaceCopyDialog.qml
    qml/RenameDevice.qml
    qml/ClearRecordings.qml
    qml/connection/ConnectionController.qml
    qml/connection/ConnectionSelector.qml
    qml/connection/ConnectionChip.qml
    qml/connection/StartCard.qml
    qml/connection/Format.js)

# The program's own controls, a module of its own (DS-2c): TelemetryControls.
# The style, TelemetryDark, is the library's (TelemetryUX::style, DS-4).
add_subdirectory(qml/TelemetryControls)

qt_add_library(telemetry_qt_client_app STATIC ${client_app_sources})
# The program's QML is one module, TelemetryClient (DS-2c): qmlcachegen compiles
# every file, and its types reach each other through the module, so no file
# imports a directory. The files keep their places under :/qt/qml/TelemetryClient
# - Main.qml at the top, connection/ and methods/ below it.
foreach(file IN LISTS client_module_qml)
    string(REGEX REPLACE "^qml/" "" alias "${file}")
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS "${alias}")
endforeach()
# Format.js is imported by its path where it is used, not as a type.
set_source_files_properties(qml/connection/Format.js PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
qt_add_qml_module(telemetry_qt_client_app
    URI TelemetryClient
    VERSION 1.0
    NO_PLUGIN
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/TelemetryClient"
    RESOURCE_PREFIX /qt/qml
    QML_FILES ${client_module_qml} ${client_methods_qml})
set_target_properties(telemetry_qt_client_app PROPERTIES FOLDER "Application/Window")
# Root groups only claim composition files; a broad TREE here would shadow
# the responsibility groups below in CMake's IDE model.
source_group("C++" FILES App.cpp App.hpp LocalPath.cpp LocalPath.hpp)
source_group("QML" FILES qml/Main.qml)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/methods" PREFIX "QML/Connection methods"
    FILES ${client_methods_qml})
# IDE groups follow responsibilities; files and resource paths stay unchanged.
source_group("C++\\Workspace" FILES WorkspaceState.cpp WorkspaceState.hpp)
source_group("C++\\Project and files" FILES
    ProjectState.cpp ProjectState.hpp
    ProjectMigration.cpp ProjectMigration.hpp
    ProjectFilesModel.cpp ProjectFilesModel.hpp
    ProjectImport.cpp ProjectImport.hpp
    ProjectCopy.cpp ProjectCopy.hpp
    ProjectPresentation.cpp ProjectPresentation.hpp
    RecentProjects.cpp RecentProjects.hpp)
source_group("C++\\History and recording" FILES
    RecordingStore.cpp RecordingStore.hpp
    WatchRecording.cpp WatchRecording.hpp
    RecordingHistory.cpp RecordingHistory.hpp
    RecordedTraces.cpp RecordedTraces.hpp
    ProjectRecordings.cpp ProjectRecordings.hpp)
source_group("C++\\Device selection" FILES EndpointSelection.cpp EndpointSelection.hpp)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/methods" PREFIX "C++/Connection methods"
    FILES ${client_methods_sources})
source_group("QML\\Shell" FILES
    qml/AppMenuBar.qml
    qml/AboutDialog.qml
    qml/StatusBar.qml
    qml/PollingChip.qml)
source_group("QML\\Docks" FILES
    qml/WatchDock.qml
    qml/TreeDock.qml
    qml/PlotDock.qml
    qml/ExtraPlotDock.qml
    qml/TrendDock.qml
    qml/DetailsDock.qml
    qml/BatchDock.qml
    qml/OwnPanelDock.qml
    qml/LogDock.qml
    qml/FilesDock.qml
    qml/ProblemsDock.qml
    qml/TransfersDock.qml)
source_group("QML\\Workspace" FILES
    qml/WorkspaceViews.qml
    qml/WorkspaceActions.qml
    qml/CommandPalette.qml
    qml/DockTitleBar.qml
    qml/DockTabBar.qml)
source_group("QML\\Project and files" FILES
    qml/FilesExplorer.qml
    qml/ExplorerSection.qml
    qml/ProjectExplorer.qml
    qml/ProjectSettings.qml
    qml/NewProjectDialog.qml
    qml/StartProblem.qml
    qml/RecentProjectRows.qml
    qml/WriteToDevice.qml)
source_group("QML\\History and recording" FILES
    qml/TrendContent.qml
    qml/HistoryContent.qml
    qml/TrendRunPicker.qml
    qml/TrendAddValue.qml
    qml/ClearRecordings.qml)
source_group("QML\\Device" FILES
    qml/EndpointDiscardDialog.qml
    qml/RenameDevice.qml)
source_group("QML\\Diagnostics" FILES
    qml/StatusProblems.qml
    qml/LogPanel.qml
    qml/ProjectProblems.qml
    qml/RangeProblems.qml
    qml/ProblemsPanel.qml)
source_group("QML\\Connection" FILES
    qml/connection/ConnectionController.qml
    qml/connection/ConnectionSelector.qml
    qml/connection/ConnectionChip.qml
    qml/connection/StartCard.qml
    qml/connection/Format.js)
target_include_directories(telemetry_qt_client_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(telemetry_qt_client_app PUBLIC cxx_std_20)
target_link_libraries(telemetry_qt_client_app PUBLIC
    TelemetryUX::style
    client_controls
    TelemetryUX::qt_connection
    KDAB::kddockwidgets
    Qt6::Concurrent
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Sql)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    target_link_libraries(telemetry_qt_client_app PUBLIC telemetry_demo_device)
    target_compile_definitions(telemetry_qt_client_app PUBLIC TELEMETRY_CLIENT_EMULATED_DEVICE=1)
endif()

qt_add_executable(telemetry-qt-client main.cpp)
set_target_properties(telemetry-qt-client PROPERTIES FOLDER "Application")
# The one place the version is written: --version and About show it.
target_compile_definitions(telemetry-qt-client PRIVATE TELEMETRY_CLIENT_VERSION="${PROJECT_VERSION}")
target_link_libraries(telemetry-qt-client PRIVATE telemetry_qt_client_app)
qt_import_qml_plugins(telemetry-qt-client)
