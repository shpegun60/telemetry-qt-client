# The client's checks: one executable that drives the real window, and the
# Python drivers beside it that start the windowless emulated device.
find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
qt_add_executable(telemetry-qt-client-checks checks.cpp SmokeTest.cpp SmokeTest.hpp
    Lifecycle.cpp Lifecycle.hpp Watchlist.cpp Watchlist.hpp Batch.cpp Batch.hpp
    WideValues.cpp WideValues.hpp FilesOnly.cpp FilesOnly.hpp Perspectives.cpp Perspectives.hpp
    CommandPalette.cpp CommandPalette.hpp EndpointSelectionUi.cpp EndpointSelectionUi.hpp
    EndpointSelectionCheck.cpp EndpointSelectionCheck.hpp
    ProjectFiles.cpp ProjectFiles.hpp
    ProjectWorkflow.cpp ProjectWorkflow.hpp ProjectPresentationCheck.cpp ProjectPresentationCheck.hpp
    ProjectCloseCheck.cpp ProjectCloseCheck.hpp NativeWarnings.hpp)
# WideValues writes a values file with the SDK's own writer.
target_link_libraries(telemetry-qt-client-checks PRIVATE telemetry_qt_client_app
    Telemetry::core Telemetry::resource_adapter Qt6::Test)
qt_import_qml_plugins(telemetry-qt-client-checks)

# Storage checks have their own QtCore event loop and no window/device.
qt_add_executable(telemetry-project-state-checks ProjectStateCheck.cpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp)
target_include_directories(telemetry-project-state-checks PRIVATE ../app)
target_link_libraries(telemetry-project-state-checks PRIVATE Qt6::Core)
add_test(NAME project-state COMMAND telemetry-project-state-checks)
qt_add_executable(telemetry-project-import-checks ProjectImportCheck.cpp
    ../app/ProjectImport.cpp ../app/ProjectImport.hpp ../app/ProjectState.cpp ../app/ProjectState.hpp)
target_include_directories(telemetry-project-import-checks PRIVATE ../app)
target_compile_features(telemetry-project-import-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-import-checks PRIVATE Qt6::Core)
add_test(NAME project-import COMMAND telemetry-project-import-checks)

# A recording has one worker-owned SQLite connection. These checks exercise
# exact samples, transaction failures and bounded backpressure without a GUI.
find_package(Qt6 6.12 REQUIRED COMPONENTS Sql)
qt_add_executable(telemetry-recording-store-checks RecordingStoreCheck.cpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp)
target_include_directories(telemetry-recording-store-checks PRIVATE ../app)
target_compile_features(telemetry-recording-store-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-recording-store-checks PRIVATE Qt6::Core Qt6::Sql)
add_test(NAME recording-store COMMAND telemetry-recording-store-checks)

# A separate process deliberately emits failed-incubation info messages. The
# window checks must reject the same diagnostics without rejecting normal info.
qt_add_executable(telemetry-native-warnings-checks NativeWarningsInfoCheck.cpp NativeWarnings.hpp)
target_link_libraries(telemetry-native-warnings-checks PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME native-warnings COMMAND telemetry-native-warnings-checks)
