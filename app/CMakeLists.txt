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

find_package(Qt6 6.12 REQUIRED COMPONENTS Sql Graphs)
add_library(telemetry_qt_client_app STATIC App.cpp App.hpp WorkspaceState.cpp WorkspaceState.hpp
    ProjectState.cpp ProjectState.hpp ProjectFilesModel.cpp ProjectFilesModel.hpp
    ProjectImport.cpp ProjectImport.hpp ProjectPresentation.cpp ProjectPresentation.hpp
    EndpointSelection.cpp EndpointSelection.hpp RecordingStore.cpp RecordingStore.hpp
    WatchRecording.cpp WatchRecording.hpp RecordingHistory.cpp RecordingHistory.hpp
    HistoryView.cpp HistoryView.hpp ${client_methods_sources})
qt_add_resources(telemetry_qt_client_app "client-ui" PREFIX "/" BASE qml FILES
    qml/Main.qml qml/WorkspaceViews.qml qml/WorkspaceActions.qml qml/CommandPalette.qml qml/AppMenuBar.qml qml/AboutDialog.qml qml/TrendContent.qml qml/DockTitleBar.qml qml/DockTabBar.qml
    qml/FilesExplorer.qml qml/ExplorerSection.qml qml/ProjectExplorer.qml qml/ProjectSettings.qml
    qml/EndpointDiscardDialog.qml qml/HistoryContent.qml qml/HistoryPlot.qml
    qml/StatusBar.qml qml/StatusProblems.qml qml/LogPanel.qml qml/ProblemsPanel.qml qml/PollingChip.qml qml/WriteToDevice.qml qml/RenameDevice.qml
    qml/connection/ConnectionController.qml qml/connection/ConnectionSelector.qml
    qml/connection/ConnectionChip.qml qml/connection/StartCard.qml qml/connection/Format.js
    qml/TelemetryDark/qmldir qml/TelemetryDark/TabButton.qml qml/TelemetryDark/TextField.qml qml/TelemetryDark/MenuItem.qml qml/TelemetryDark/Menu.qml qml/TelemetryDark/Button.qml
    qml/TelemetryDark/CheckBox.qml qml/TelemetryDark/ToolButton.qml qml/TelemetryDark/ComboBox.qml
    qml/TelemetryDark/SpinBox.qml qml/TelemetryDark/MenuBar.qml qml/TelemetryDark/MenuBarItem.qml qml/TelemetryDark/ToolSeparator.qml
    qml/TelemetryDark/DialogButtonBox.qml qml/TelemetryDark/Dialog.qml
    qml/TelemetryControls/qmldir qml/TelemetryControls/HeaderButton.qml
    qml/TelemetryControls/LinkButton.qml qml/TelemetryControls/ListRow.qml)
qt_add_resources(telemetry_qt_client_app "client-methods" PREFIX "/methods" BASE methods FILES
    ${client_methods_qml})
target_include_directories(telemetry_qt_client_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(telemetry_qt_client_app PUBLIC cxx_std_20)
target_link_libraries(telemetry_qt_client_app PUBLIC TelemetryUX::qt_connection KDAB::kddockwidgets
    Qt6::Quick Qt6::QuickControls2 Qt6::Sql Qt6::Graphs)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    target_link_libraries(telemetry_qt_client_app PUBLIC telemetry_demo_device)
    target_compile_definitions(telemetry_qt_client_app PUBLIC TELEMETRY_CLIENT_EMULATED_DEVICE=1)
endif()

qt_add_executable(telemetry-qt-client main.cpp)
target_link_libraries(telemetry-qt-client PRIVATE telemetry_qt_client_app)
qt_import_qml_plugins(telemetry-qt-client)
