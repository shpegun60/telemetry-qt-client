# The client's checks: one executable that drives the real window, and the
# Python drivers beside it that start the windowless emulated device.
find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
qt_add_executable(telemetry-qt-client-checks
    checks.cpp
    SmokeTest.cpp SmokeTest.hpp
    Lifecycle.cpp Lifecycle.hpp
    Watchlist.cpp Watchlist.hpp WatchlistBatch.cpp WatchMeasure.cpp
    Batch.cpp Batch.hpp
    WideValues.cpp WideValues.hpp
    FilesOnly.cpp FilesOnly.hpp
    FileLifecycle.cpp FileLifecycle.hpp
    Perspectives.cpp Perspectives.hpp
    CommandPalette.cpp CommandPalette.hpp
    EndpointSelectionUi.cpp EndpointSelectionUi.hpp
    EndpointSelectionCheck.cpp EndpointSelectionCheck.hpp
    RecordingWindowCheck.cpp RecordingWindowCheck.hpp
    ProjectFiles.cpp ProjectFiles.hpp
    ProjectWorkflow.cpp ProjectWorkflow.hpp
    ProjectPresentationCheck.cpp ProjectPresentationCheck.hpp
    ProjectCloseCheck.cpp ProjectCloseCheck.hpp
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

# Storage checks have their own QtCore event loop and no window/device.
qt_add_executable(telemetry-project-state-checks ProjectStateCheck.cpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp
    ../app/ProjectMigration.cpp ../app/ProjectMigration.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-project-state-checks PRIVATE ../app)
target_link_libraries(telemetry-project-state-checks PRIVATE Qt6::Core)
add_test(NAME project-state COMMAND telemetry-project-state-checks)
# Projects from before the project file: the one-way conversion, with a real
# recording past MAX_PATH read again through HistoryView.
qt_add_executable(telemetry-project-migration-checks ProjectMigrationCheck.cpp MultiHistoryFixture.hpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp
    ../app/ProjectMigration.cpp ../app/ProjectMigration.hpp
    ../app/HistoryView.cpp ../app/HistoryView.hpp
    ../app/RecordingHistory.cpp ../app/RecordingHistory.hpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-project-migration-checks PRIVATE ../app)
target_compile_features(telemetry-project-migration-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-migration-checks PRIVATE Qt6::Core Qt6::Sql)
add_test(NAME project-migration COMMAND telemetry-project-migration-checks)
qt_add_executable(telemetry-project-import-checks ProjectImportCheck.cpp
    ../app/ProjectImport.cpp ../app/ProjectImport.hpp
    ../app/ProjectCopy.cpp ../app/ProjectCopy.hpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp
    ../app/ProjectMigration.cpp ../app/ProjectMigration.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-project-import-checks PRIVATE ../app)
target_compile_features(telemetry-project-import-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-import-checks PRIVATE Qt6::Core Qt6::Concurrent)
add_test(NAME project-import COMMAND telemetry-project-import-checks)
# Save as: the copy of a whole project, its exclusions, Cancel and a failed
# read leaving nothing, a real recording copied past MAX_PATH and opened again.
qt_add_executable(telemetry-project-copy-checks ProjectCopyCheck.cpp MultiHistoryFixture.hpp
    ../app/ProjectCopy.cpp ../app/ProjectCopy.hpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp
    ../app/ProjectMigration.cpp ../app/ProjectMigration.hpp
    ../app/HistoryView.cpp ../app/HistoryView.hpp
    ../app/RecordingHistory.cpp ../app/RecordingHistory.hpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-project-copy-checks PRIVATE ../app)
target_compile_features(telemetry-project-copy-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-copy-checks PRIVATE Qt6::Core Qt6::Concurrent Qt6::Sql)
add_test(NAME project-copy COMMAND telemetry-project-copy-checks)

# A recording has one worker-owned SQLite connection. These checks exercise
# exact samples, transaction failures and bounded backpressure without a GUI.
find_package(Qt6 6.12 REQUIRED COMPONENTS Sql)
qt_add_executable(telemetry-recording-store-checks RecordingStoreCheck.cpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-recording-store-checks PRIVATE ../app)
target_compile_features(telemetry-recording-store-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-recording-store-checks PRIVATE
    Qt6::Core
    Qt6::Sql)
add_test(NAME recording-store COMMAND telemetry-recording-store-checks)

qt_add_executable(telemetry-recording-history-checks RecordingHistoryCheck.cpp
    ../app/RecordingHistory.cpp ../app/RecordingHistory.hpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-recording-history-checks PRIVATE ../app)
target_compile_features(telemetry-recording-history-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-recording-history-checks PRIVATE
    Qt6::Core
    Qt6::Sql)
add_test(NAME recording-history COMMAND telemetry-recording-history-checks)

qt_add_executable(telemetry-watch-recording-checks WatchRecordingCheck.cpp
    ../app/WatchRecording.cpp ../app/WatchRecording.hpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp
    ../app/RecordingHistory.cpp ../app/RecordingHistory.hpp
    ../app/HistoryView.cpp ../app/HistoryView.hpp
    ../app/ProjectRecordings.cpp ../app/ProjectRecordings.hpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp
    ../app/ProjectMigration.cpp ../app/ProjectMigration.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-watch-recording-checks PRIVATE ../app)
target_compile_features(telemetry-watch-recording-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-watch-recording-checks PRIVATE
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

# Readonly history presentation has one bounded reader and no device access.
qt_add_executable(telemetry-history-view-checks HistoryViewCheck.cpp MultiHistoryFixture.hpp
    ../app/HistoryView.cpp ../app/HistoryView.hpp
    ../app/RecordingHistory.cpp ../app/RecordingHistory.hpp
    ../app/RecordingStore.cpp ../app/RecordingStore.hpp
    ../app/ProjectState.cpp ../app/ProjectState.hpp
    ../app/ProjectMigration.cpp ../app/ProjectMigration.hpp
    ../app/LocalPath.cpp ../app/LocalPath.hpp)
target_include_directories(telemetry-history-view-checks PRIVATE ../app)
target_compile_features(telemetry-history-view-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-history-view-checks PRIVATE
    Qt6::Core
    Qt6::Sql)
add_test(NAME history-view COMMAND telemetry-history-view-checks)

# Public native Graphs checks load the actual client QML/style resources. Their
# fixtures supply bounded offline values; they never create a device/session.
find_package(Qt6 6.12 REQUIRED COMPONENTS Graphs)
qt_add_executable(telemetry-history-plot-checks
    HistoryPlotCheck.cpp
    NativeWarnings.hpp)
qt_add_resources(telemetry-history-plot-checks history-plot-fixture
    PREFIX "/" BASE history FILES history/HistoryPlotFixture.qml)
target_link_libraries(telemetry-history-plot-checks PRIVATE
    telemetry_qt_client_app
    Qt6::Graphs
    Qt6::Test)
qt_import_qml_plugins(telemetry-history-plot-checks)
add_test(NAME history-plot COMMAND telemetry-history-plot-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-plot")

qt_add_executable(telemetry-history-content-checks
    HistoryContentCheck.cpp
    NativeWarnings.hpp)
qt_add_resources(telemetry-history-content-checks history-content-fixture
    PREFIX "/" BASE history FILES history/HistoryContentFixture.qml)
target_link_libraries(telemetry-history-content-checks PRIVATE
    telemetry_qt_client_app
    Qt6::Graphs
    Qt6::Test)
qt_import_qml_plugins(telemetry-history-content-checks)
add_test(NAME history-content COMMAND telemetry-history-content-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-content")

# The multiseries journey reads a real project SQLite database through the
# production HistoryView and QML, rather than substituting a controller stub.
qt_add_executable(telemetry-history-multi-checks
    MultiHistoryWindowCheck.cpp MultiHistoryFixture.hpp NativeWarnings.hpp)
qt_add_resources(telemetry-history-multi-checks history-multi-fixture
    PREFIX "/" BASE history FILES history/MultiHistoryWindowFixture.qml)
target_link_libraries(telemetry-history-multi-checks PRIVATE
    telemetry_qt_client_app
    Qt6::Graphs
    Qt6::Test
    Qt6::Sql)
qt_import_qml_plugins(telemetry-history-multi-checks)
add_test(NAME history-multi COMMAND telemetry-history-multi-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-multi")

# The reusable Details panel runs over a real Session/device with the client's
# actual control style, including compact and horizontally scrolled layouts.
qt_add_executable(telemetry-details-ui-checks DetailsUiCheck.cpp NativeWarnings.hpp)
qt_add_resources(telemetry-details-ui-checks details-ui-fixture
    PREFIX "/" BASE details FILES details/DetailsWindowFixture.qml)
target_link_libraries(telemetry-details-ui-checks PRIVATE
    telemetry_qt_client_app
    telemetry_demo_device
    Qt6::Test)
qt_import_qml_plugins(telemetry-details-ui-checks)
add_test(NAME details-ui COMMAND telemetry-details-ui-checks
    "${CMAKE_CURRENT_BINARY_DIR}/details-ui")

# Trend's Follow measured: a live recording read through the production
# HistoryView and window. A measurement, not a check: not in CTest or run_all.
qt_add_executable(telemetry-history-measure HistoryMeasure.cpp)
qt_add_resources(telemetry-history-measure history-measure-fixture
    PREFIX "/" BASE history FILES history/MultiHistoryWindowFixture.qml)
target_link_libraries(telemetry-history-measure PRIVATE
    telemetry_qt_client_app
    Qt6::Graphs
    Qt6::Sql)
qt_import_qml_plugins(telemetry-history-measure)
set_target_properties(telemetry-history-measure PROPERTIES FOLDER "Measurements")

set_target_properties(
    telemetry-qt-client-checks
    telemetry-project-state-checks
    telemetry-project-migration-checks
    telemetry-project-import-checks
    telemetry-project-copy-checks
    telemetry-recording-store-checks
    telemetry-recording-history-checks
    telemetry-watch-recording-checks
    telemetry-native-warnings-checks
    telemetry-history-view-checks
    telemetry-history-plot-checks
    telemetry-history-content-checks
    telemetry-history-multi-checks
    telemetry-details-ui-checks
    PROPERTIES FOLDER "Checks")
