# The program: its window and setup (a library shared with the checks) and the
# executable the user runs.
# The program by topic: each directory holds the C++ and the QML of one of them
# (README, "Editing the program in Qt Creator").
# Connection methods: each in its own directory under connection/, listed once in
# connection/Methods.cpp (doc/CONNECTION_METHODS.md).
set(client_methods_sources
    connection/ConnectionMethod.cpp connection/ConnectionMethod.hpp
    connection/Methods.cpp connection/Methods.hpp
    connection/tcp/TcpMethod.cpp connection/tcp/TcpMethod.hpp)
set(client_methods_qml connection/tcp/TcpSettings.qml)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    list(APPEND client_methods_sources
        connection/emulated/EmulatedDeviceMethod.cpp connection/emulated/EmulatedDeviceMethod.hpp)
    list(APPEND client_methods_qml connection/emulated/EmulatedDeviceWindow.qml)
endif()
if(TELEMETRY_CLIENT_SERIAL)
    list(APPEND client_methods_sources
        connection/serial/Port.cpp connection/serial/Port.hpp
        connection/serial/PortWords.cpp connection/serial/PortWords.hpp
        connection/serial/PortLink.cpp connection/serial/PortLink.hpp
        connection/serial/LineFramer.cpp connection/serial/LineFramer.hpp
        connection/serial/PortTransport.cpp connection/serial/PortTransport.hpp
        connection/serial/SerialMethod.cpp connection/serial/SerialMethod.hpp)
    list(APPEND client_methods_qml connection/serial/ChoiceField.qml connection/serial/SerialSettings.qml)
endif()

set(client_app_sources
    App.cpp App.hpp
    AskApart.hpp
    workspace/WorkspaceState.cpp workspace/WorkspaceState.hpp
    workspace/ViewSettings.cpp workspace/ViewSettings.hpp
    project/ProjectState.cpp project/ProjectState.hpp
    project/ProjectMigration.cpp project/ProjectMigration.hpp
    project/ProjectImport.cpp project/ProjectImport.hpp
    project/ProjectCopy.cpp project/ProjectCopy.hpp
    project/ProjectPresentation.cpp project/ProjectPresentation.hpp
    project/ProjectPlan.cpp project/ProjectPlan.hpp
    project/RecentProjects.cpp project/RecentProjects.hpp
    project/DeviceModelCopy.cpp project/DeviceModelCopy.hpp
    files/ProjectFilesModel.cpp files/ProjectFilesModel.hpp
    files/FileStamp.hpp
    recording/Recording.hpp
    recording/WatchRecording.cpp recording/WatchRecording.hpp
    recording/ProjectTraces.cpp recording/ProjectTraces.hpp
    recording/ProjectRecordings.cpp recording/ProjectRecordings.hpp
    device/EndpointSelection.cpp device/EndpointSelection.hpp
    program/ProgramSource.cpp program/ProgramSource.hpp
    program/ProgramNeeds.cpp program/ProgramNeeds.hpp
    program/ProgramMaker.cpp program/ProgramMaker.hpp
    program/OwnPrograms.cpp program/OwnPrograms.hpp
    program/ProgramScripts.cpp program/ProgramScripts.hpp
    program/ProgramMemory.cpp program/ProgramMemory.hpp
    connection/ConnectionHistory.cpp connection/ConnectionHistory.hpp
    connection/ConnectionCloser.hpp
    ${client_methods_sources})
set(client_module_qml
    Main.qml
    workspace/AboutDialog.qml
    workspace/AppMenuBar.qml
    workspace/CommandPalette.qml
    workspace/DockTabBar.qml
    workspace/DockTitleBar.qml
    workspace/StatusBar.qml
    workspace/WorkspaceActions.qml
    workspace/WorkspaceViews.qml
    project/NewProjectDialog.qml
    project/ProjectProblems.qml
    project/ProjectSettings.qml
    project/RecentProjectRows.qml
    project/StartProblem.qml
    files/DownloadedOverDialog.qml
    files/DownloadQuestions.qml
    files/ExplorerSection.qml
    files/FilesDock.qml
    files/FilesExplorer.qml
    files/ProjectExplorer.qml
    files/ReplaceCopyDialog.qml
    files/TransfersDock.qml
    files/ViewerDock.qml
    files/WriteToDevice.qml
    recording/ClearRecordings.qml
    recording/CloseWhileSaving.qml
    recording/HistoryContent.qml
    recording/RunRows.qml
    recording/TrendAddValue.qml
    recording/TrendContent.qml
    recording/TrendDock.qml
    recording/TrendRunPicker.qml
    connection/ConnectionChip.qml
    connection/ConnectionController.qml
    connection/ConnectionSelector.qml
    connection/Format.js
    connection/StartCard.qml
    device/BatchDock.qml
    device/CloseDuringCall.qml
    device/DetailsDock.qml
    device/EndpointDiscardDialog.qml
    device/RenameDevice.qml
    device/TreeDock.qml
    watch/ArraysDock.qml
    watch/ExtraPlotDock.qml
    watch/PlotDock.qml
    watch/PollingChip.qml
    watch/WatchDock.qml
    diagnostics/LogDock.qml
    diagnostics/ProblemsDock.qml
    program/ByHand.js
    program/CodeLines.qml
    program/HandSheet.qml
    program/MissingThings.qml
    program/NewProgram.qml
    program/OwnProgramList.qml
    program/OwnProgramRow.qml
    program/OwnProgramWindow.qml
    program/ProblemBlock.qml
    program/ProgramCreated.qml
    program/ProgramFields.qml
    program/Words.js
    program/WorksWith.qml)

# The program's own controls, a module of its own (DS-2c): TelemetryControls.
# The style, TelemetryDark, is the library's (TelemetryUX::style, DS-4).
add_subdirectory(TelemetryControls)

qt_add_library(telemetry_qt_client_lib STATIC ${client_app_sources})
# The program's QML is one module, TelemetryClient (DS-2c): qmlcachegen compiles
# every file, and its types reach each other through the module, so no file
# imports a directory. A file's place under app/ is its place under
# :/qt/qml/TelemetryClient.
# These are imported by their path where they are used, not as types.
set_source_files_properties(connection/Format.js program/ByHand.js program/Words.js PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
qt_add_qml_module(telemetry_qt_client_lib
    URI TelemetryClient
    VERSION 1.0
    NO_PLUGIN
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/TelemetryClient"
    RESOURCE_PREFIX /qt/qml
    QML_FILES ${client_module_qml} ${client_methods_qml})
# Qt Creator shows the files as they lie on the disk; this is no list to keep,
# it is the lists the target is built from.
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    main.cpp ${client_app_sources} ${client_module_qml} ${client_methods_qml})
# Main.qml lies beside this file, so it has no directory to be grouped by, and
# Qt would file it under "Source Files". Qt Creator shows a group named TREE as
# the target itself; the slash keeps CMake from reading its own keyword TREE.
source_group("/TREE" FILES Main.qml)
target_include_directories(telemetry_qt_client_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
# The scripts "Your own Qt program" asks, in own-program beside the program.
add_dependencies(telemetry_qt_client_lib client_own_program)
target_compile_features(telemetry_qt_client_lib PUBLIC cxx_std_20)
target_link_libraries(telemetry_qt_client_lib PUBLIC
    TelemetryUX::style
    client_controls
    TelemetryUX::qt_connection
    KDAB::kddockwidgets
    Qt6::Concurrent
    Qt6::Quick
    Qt6::QuickControls2
    TelemetryUX::qml_recording)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    target_link_libraries(telemetry_qt_client_lib PUBLIC telemetry_demo_device_lib)
    target_compile_definitions(telemetry_qt_client_lib PUBLIC TELEMETRY_CLIENT_EMULATED_DEVICE=1)
endif()
if(TELEMETRY_CLIENT_SERIAL)
    target_link_libraries(telemetry_qt_client_lib PUBLIC Telemetry::qt_serial_transport)
    target_compile_definitions(telemetry_qt_client_lib PUBLIC TELEMETRY_CLIENT_SERIAL=1)
    # The SDK's serial framer, a header it keeps to itself, and COBS under it.
    target_include_directories(telemetry_qt_client_lib PRIVATE
        "${telemetrysdk_SOURCE_DIR}/lib" "${telemetrysdk_SOURCE_DIR}/lib/delegate" "${COBS_ROOT}/src")
endif()

qt_add_executable(telemetry-qt-client main.cpp)
# The one place the version is written: --version and About show it.
target_compile_definitions(telemetry-qt-client PRIVATE TELEMETRY_CLIENT_VERSION="${PROJECT_VERSION}")
target_link_libraries(telemetry-qt-client PRIVATE telemetry_qt_client_lib)
# Qt Creator offers a program so marked in Run, and only those: without it the
# first by name, telemetry-demo-device, would be the one Run starts. It is no
# folder of the tree.
set_target_properties(telemetry-qt-client PROPERTIES FOLDER "qtc_runnable")
qt_import_qml_plugins(telemetry-qt-client)
