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
set(client_ui_qml
    qml/Main.qml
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
    qml/connection/Format.js
    qml/TelemetryDark/qmldir
    qml/TelemetryDark/TabButton.qml
    qml/TelemetryDark/TextField.qml
    qml/TelemetryDark/MenuItem.qml
    qml/TelemetryDark/Menu.qml
    qml/TelemetryDark/Button.qml
    qml/TelemetryDark/CheckBox.qml
    qml/TelemetryDark/ToolButton.qml
    qml/TelemetryDark/ComboBox.qml
    qml/TelemetryDark/SpinBox.qml
    qml/TelemetryDark/MenuBar.qml
    qml/TelemetryDark/MenuBarItem.qml
    qml/TelemetryDark/ToolSeparator.qml
    qml/TelemetryDark/DialogButtonBox.qml
    qml/TelemetryDark/Dialog.qml
    qml/TelemetryDark/MenuSeparator.qml
    qml/TelemetryControls/qmldir
    qml/TelemetryControls/HeaderButton.qml
    qml/TelemetryControls/LinkButton.qml
    qml/TelemetryControls/ListRow.qml)

# Qt finalization exposes resource inputs as header-only IDE sources on this
# target, rather than creating a separate *_other_files target for the QML.
qt_add_library(telemetry_qt_client_app STATIC ${client_app_sources})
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
    qml/ProblemsPanel.qml)
source_group("QML\\Connection" FILES
    qml/connection/ConnectionController.qml
    qml/connection/ConnectionSelector.qml
    qml/connection/ConnectionChip.qml
    qml/connection/StartCard.qml
    qml/connection/Format.js)
set(client_style_qml ${client_ui_qml})
list(FILTER client_style_qml INCLUDE REGEX "^qml/(TelemetryDark|TelemetryControls)/")
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/qml" PREFIX "QML/Styles"
    FILES ${client_style_qml})
qt_add_resources(telemetry_qt_client_app "client-ui" PREFIX "/" BASE qml
    FILES ${client_ui_qml})
qt_add_resources(telemetry_qt_client_app "client-methods" PREFIX "/methods" BASE methods
    FILES ${client_methods_qml})
target_include_directories(telemetry_qt_client_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(telemetry_qt_client_app PUBLIC cxx_std_20)
target_link_libraries(telemetry_qt_client_app PUBLIC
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
target_link_libraries(telemetry-qt-client PRIVATE telemetry_qt_client_app)
qt_import_qml_plugins(telemetry-qt-client)
