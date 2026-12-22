# The client's checks: one executable that drives the real window, and the
# Python drivers beside it that start the windowless emulated device.
find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
qt_add_executable(telemetry-qt-client-checks
    checks.cpp
    SmokeTest.cpp SmokeTest.hpp
    Lifecycle.cpp Lifecycle.hpp
    Watchlist.cpp Watchlist.hpp WatchlistBatch.cpp WatchPushFit.cpp WatchMeasure.cpp StampMeasure.cpp
    Batch.cpp Batch.hpp
    WideValues.cpp WideValues.hpp
    FilesOnly.cpp FilesOnly.hpp
    LogLines.cpp LogLines.hpp
    FileLifecycle.cpp FileLifecycle.hpp
    Perspectives.cpp Perspectives.hpp
    CommandPalette.cpp CommandPalette.hpp
    KeyboardWalk.cpp KeyboardWalk.hpp
    ScreenContrast.cpp ScreenContrast.hpp
    KindWords.cpp KindWords.hpp
    RowMenus.cpp RowMenus.hpp
    ValueLimitsCheck.cpp ValueLimitsCheck.hpp
    EndpointSelectionUi.cpp EndpointSelectionUi.hpp
    EndpointSelectionCheck.cpp EndpointSelectionCheck.hpp
    RecordingWindowCheck.cpp RecordingWindowCheck.hpp
    ProjectFiles.cpp ProjectFiles.hpp
    ProjectWorkflow.cpp ProjectWorkflow.hpp
    ProjectPresentationCheck.cpp ProjectPresentationCheck.hpp
    ChangedDescriptor.cpp ChangedDescriptor.hpp
    ProjectCloseCheck.cpp ProjectCloseCheck.hpp
    ProjectDataCheck.cpp ProjectDataCheck.hpp
    NativeWarnings.hpp)
# WideValues writes a values file with the SDK's own writer. QmlPrivate is for
# the checks alone: they read the engine's count of creations in progress.
find_package(Qt6 6.12 REQUIRED COMPONENTS QmlPrivate)
target_link_libraries(telemetry-qt-client-checks PRIVATE
    telemetry_qt_client_app
    Telemetry::core
    Telemetry::resource_adapter
    Qt6::Test
    Qt6::QmlPrivate)
qt_import_qml_plugins(telemetry-qt-client-checks)

# The checks' QML scenes, each a resource of the programs that load it.
set(history_content_fixture history/HistoryContentFixture.qml)
set(history_multi_fixture history/MultiHistoryWindowFixture.qml)
set(details_ui_fixture details/DetailsWindowFixture.qml)

# Storage checks have their own QtCore event loop and no window/device.
qt_add_executable(telemetry-project-state-checks ProjectStateCheck.cpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-project-state-checks PRIVATE ../app)
target_link_libraries(telemetry-project-state-checks PRIVATE TelemetryUX::recording Qt6::Core)
add_test(NAME project-state COMMAND telemetry-project-state-checks)
# Projects from before the project file: the one-way conversion, with a real
# recording past MAX_PATH read again through RecordedTraces.
qt_add_executable(telemetry-project-migration-checks ProjectMigrationCheck.cpp MultiHistoryFixture.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp)
target_include_directories(telemetry-project-migration-checks PRIVATE ../app)
target_compile_features(telemetry-project-migration-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-migration-checks PRIVATE TelemetryUX::qml_recording TelemetryUX::qt_connection Qt6::Core Qt6::Sql)
add_test(NAME project-migration COMMAND telemetry-project-migration-checks)
qt_add_executable(telemetry-project-import-checks ProjectImportCheck.cpp
    ../app/project/ProjectImport.cpp ../app/project/ProjectImport.hpp
    ../app/project/ProjectCopy.cpp ../app/project/ProjectCopy.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-project-import-checks PRIVATE ../app)
target_compile_features(telemetry-project-import-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-import-checks PRIVATE TelemetryUX::recording Qt6::Core Qt6::Concurrent)
add_test(NAME project-import COMMAND telemetry-project-import-checks)
# Save as: the copy of a whole project, its exclusions, Cancel and a failed
# read leaving nothing, a real recording copied past MAX_PATH and opened again.
qt_add_executable(telemetry-project-copy-checks ProjectCopyCheck.cpp MultiHistoryFixture.hpp
    ../app/project/ProjectCopy.cpp ../app/project/ProjectCopy.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp)
target_include_directories(telemetry-project-copy-checks PRIVATE ../app)
target_compile_features(telemetry-project-copy-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-copy-checks PRIVATE TelemetryUX::qml_recording TelemetryUX::qt_connection Qt6::Core Qt6::Concurrent Qt6::Sql)
add_test(NAME project-copy COMMAND telemetry-project-copy-checks)

# The recording store's and reader's own checks are telemetry-ux's, where they are.
qt_add_executable(telemetry-watch-recording-checks WatchRecordingCheck.cpp
    ../app/recording/WatchRecording.cpp ../app/recording/WatchRecording.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp
    ../app/recording/ProjectRecordings.cpp ../app/recording/ProjectRecordings.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-watch-recording-checks PRIVATE ../app)
target_compile_features(telemetry-watch-recording-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-watch-recording-checks PRIVATE TelemetryUX::qml_recording
    TelemetryUX::qt_connection
    telemetry_demo_device
    Qt6::Core
    Qt6::Sql)
add_test(NAME watch-recording COMMAND telemetry-watch-recording-checks
    "${CMAKE_CURRENT_BINARY_DIR}/watch-recording-evidence")

# A separate process deliberately emits failed-incubation info messages. The
# window checks must reject the same diagnostics without rejecting normal info.
qt_add_executable(telemetry-native-warnings-checks
    NativeWarningsInfoCheck.cpp
    NativeWarnings.hpp)
target_link_libraries(telemetry-native-warnings-checks PRIVATE
    Qt6::Core
    Qt6::Gui)
add_test(NAME native-warnings COMMAND telemetry-native-warnings-checks)

# The Trend's recorded runs (TR-2) read into the Plot's traces: one bounded
# reader over real recordings, no window and no device.
qt_add_executable(telemetry-recorded-traces-checks RecordedTracesCheck.cpp MultiHistoryFixture.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-recorded-traces-checks PRIVATE ../app)
target_compile_features(telemetry-recorded-traces-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-recorded-traces-checks PRIVATE TelemetryUX::qml_recording
    TelemetryUX::qt_connection
    Qt6::Core
    Qt6::Sql)
add_test(NAME recorded-traces COMMAND telemetry-recorded-traces-checks)

# The Trend's window checks load the actual client QML and style over real
# recordings; they never create a device or a session.
qt_add_executable(telemetry-history-content-checks
    HistoryContentCheck.cpp MultiHistoryFixture.hpp
    NativeWarnings.hpp)
qt_add_resources(telemetry-history-content-checks history-content-fixture
    PREFIX "/" BASE history FILES ${history_content_fixture}
    OUTPUT_TARGETS history_content_fixture_helpers)
if(history_content_fixture_helpers)
    set_target_properties(${history_content_fixture_helpers} PROPERTIES FOLDER "Generated")
endif()
target_link_libraries(telemetry-history-content-checks PRIVATE
    telemetry_qt_client_app
    Qt6::Test
    Qt6::Sql
    Qt6::QmlPrivate)
qt_import_qml_plugins(telemetry-history-content-checks)
add_test(NAME history-content COMMAND telemetry-history-content-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-content")

# The multiseries journey reads a real project SQLite database through the
# production RecordedTraces and QML, rather than substituting a controller stub.
qt_add_executable(telemetry-history-multi-checks
    MultiHistoryWindowCheck.cpp MultiHistoryFixture.hpp NativeWarnings.hpp)
qt_add_resources(telemetry-history-multi-checks history-multi-fixture
    PREFIX "/" BASE history FILES ${history_multi_fixture}
    OUTPUT_TARGETS history_multi_fixture_helpers)
if(history_multi_fixture_helpers)
    set_target_properties(${history_multi_fixture_helpers} PROPERTIES FOLDER "Generated")
endif()
target_link_libraries(telemetry-history-multi-checks PRIVATE
    telemetry_qt_client_app
    Qt6::Test
    Qt6::Sql)
qt_import_qml_plugins(telemetry-history-multi-checks)
add_test(NAME history-multi COMMAND telemetry-history-multi-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-multi")

# The reusable Details panel runs over a real Session/device with the client's
# actual control style, including compact and horizontally scrolled layouts.
qt_add_executable(telemetry-details-ui-checks DetailsUiCheck.cpp NativeWarnings.hpp)
qt_add_resources(telemetry-details-ui-checks details-ui-fixture
    PREFIX "/" BASE details FILES ${details_ui_fixture}
    OUTPUT_TARGETS details_ui_fixture_helpers)
if(details_ui_fixture_helpers)
    set_target_properties(${details_ui_fixture_helpers} PROPERTIES FOLDER "Generated")
endif()
target_link_libraries(telemetry-details-ui-checks PRIVATE
    telemetry_qt_client_app
    telemetry_demo_device
    Qt6::Test)
qt_import_qml_plugins(telemetry-details-ui-checks)
add_test(NAME details-ui COMMAND telemetry-details-ui-checks
    "${CMAKE_CURRENT_BINARY_DIR}/details-ui")

# Trend's Follow measured: a live recording read through the production
# RecordedTraces and window. A measurement, not a check: not in CTest or run_all.
qt_add_executable(telemetry-history-measure HistoryMeasure.cpp)
qt_add_resources(telemetry-history-measure history-measure-fixture
    PREFIX "/" BASE history FILES ${history_multi_fixture}
    OUTPUT_TARGETS history_measure_fixture_helpers)
if(history_measure_fixture_helpers)
    set_target_properties(${history_measure_fixture_helpers} PROPERTIES FOLDER "Generated")
endif()
target_link_libraries(telemetry-history-measure PRIVATE
    telemetry_qt_client_app
    Qt6::Sql)
qt_import_qml_plugins(telemetry-history-measure)

# Which models of the emulated device list /telemetry/modbus.bin: Basic its map,
# Rich and Large none (a map not declared has no file). A real localhost device
# and session, no window.
qt_add_executable(telemetry-demo-modbus-file-checks DemoModbusFileCheck.cpp)
target_link_libraries(telemetry-demo-modbus-file-checks PRIVATE
    telemetry_qt_client_app
    telemetry_demo_device
    Qt6::Core)
add_test(NAME demo-modbus-file COMMAND telemetry-demo-modbus-file-checks)

# The emulated device keeps producing while the GUI thread is busy: its own
# simulated Counter advances through a 500 ms stall of this thread.
qt_add_executable(telemetry-demo-thread-checks DemoDeviceThreadCheck.cpp)
target_link_libraries(telemetry-demo-thread-checks PRIVATE
    telemetry_qt_client_app
    telemetry_demo_device
    Qt6::Core)
add_test(NAME demo-thread COMMAND telemetry-demo-thread-checks)

# Qt Creator shows the files as they lie on the disk: every target of this
# directory by its own sources. Sources of ../app belong to app/ and the
# generated ones to the build.
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    ${history_content_fixture} ${history_multi_fixture} ${details_ui_fixture})
get_property(client_check_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(target IN LISTS client_check_targets)
    get_target_property(sources ${target} SOURCES)
    set(own_sources)
    foreach(source IN LISTS sources)
        cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            NORMALIZE OUTPUT_VARIABLE path)
        cmake_path(IS_PREFIX CMAKE_CURRENT_SOURCE_DIR "${path}" inside)
        if(inside)
            list(APPEND own_sources "${path}")
        endif()
    endforeach()
    if(own_sources)
        source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${own_sources})
    endif()
endforeach()
