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
    WorkspaceState.cpp WorkspaceState.hpp
    ProjectState.cpp ProjectState.hpp
    ProjectMigration.cpp ProjectMigration.hpp
    ProjectFilesModel.cpp ProjectFilesModel.hpp
    ProjectImport.cpp ProjectImport.hpp
    ProjectCopy.cpp ProjectCopy.hpp
    ProjectPresentation.cpp ProjectPresentation.hpp
    RecentProjects.cpp RecentProjects.hpp
    EndpointSelection.cpp EndpointSelection.hpp
    Recording.hpp
    WatchRecording.cpp WatchRecording.hpp
    ProjectTraces.cpp ProjectTraces.hpp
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
    QML_FILES ${client_module_qml} ${client_methods_qml}
    OUTPUT_TARGETS client_module_helpers)
# The helper targets Qt makes for the module's resources.
if(client_module_helpers)
    set_target_properties(${client_module_helpers} PROPERTIES FOLDER "Generated")
endif()
# Qt Creator shows the files as they lie on the disk; this is no list to keep,
# it is the lists the target is built from.
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    main.cpp ${client_app_sources} ${client_module_qml} ${client_methods_qml})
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
    TelemetryUX::qml_recording)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    target_link_libraries(telemetry_qt_client_app PUBLIC telemetry_demo_device)
    target_compile_definitions(telemetry_qt_client_app PUBLIC TELEMETRY_CLIENT_EMULATED_DEVICE=1)
endif()

qt_add_executable(telemetry-qt-client main.cpp)
# The one place the version is written: --version and About show it.
target_compile_definitions(telemetry-qt-client PRIVATE TELEMETRY_CLIENT_VERSION="${PROJECT_VERSION}")
target_link_libraries(telemetry-qt-client PRIVATE telemetry_qt_client_app)
qt_import_qml_plugins(telemetry-qt-client)
