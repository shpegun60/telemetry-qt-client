# The client's checks: one executable that drives the real window, and the
# Python drivers beside it that start the windowless emulated device.
find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
# By topic, as app/ is: a header of another directory is named "topic/X.hpp".
include_directories("${CMAKE_CURRENT_SOURCE_DIR}")
qt_add_executable(telemetry-qt-client-checks
    checks.cpp
    connection/SmokeTest.cpp connection/SmokeTest.hpp
    connection/Lifecycle.cpp connection/Lifecycle.hpp
    connection/EmulatedInputs.cpp connection/EmulatedInputs.hpp
    connection/StartKeys.cpp connection/StartKeys.hpp
    connection/OneKind.cpp connection/OneKind.hpp
    project/KeptMapCheck.cpp project/KeptMapCheck.hpp
    connection/LookAgain.cpp connection/LookAgain.hpp
    watch/PlotDrops.cpp watch/PlotDrops.hpp
    watch/ArraysTab.cpp watch/ArraysTab.hpp AnswerQuestion.hpp
    watch/Watchlist.cpp watch/Watchlist.hpp watch/WatchlistBatch.cpp watch/WatchPushFit.cpp watch/WatchMeasure.cpp watch/StampMeasure.cpp
    device/Batch.cpp device/Batch.hpp
    device/DeviceNamesCheck.cpp device/DeviceNamesCheck.hpp
    device/DevicePlacesCheck.cpp device/DevicePlacesCheck.hpp
    device/CloseDuringCall.cpp device/CloseDuringCall.hpp
    device/QuestionAndDecimals.cpp device/QuestionAndDecimals.hpp
    device/CloseTogether.cpp device/CloseTogether.hpp device/HeldLink.hpp
    files/WideValues.cpp files/WideValues.hpp
    files/FilesOnly.cpp files/FilesOnly.hpp
    files/EndpointRequests.cpp files/EndpointRequests.hpp
    workspace/LogAndProblems.cpp workspace/LogAndProblems.hpp
    workspace/LogLines.cpp workspace/LogLines.hpp
    files/FileLifecycle.cpp files/FileLifecycle.hpp
    workspace/Perspectives.cpp workspace/Perspectives.hpp
    workspace/RetiredPanels.cpp workspace/RetiredPanels.hpp
    workspace/CommandPalette.cpp workspace/CommandPalette.hpp
    workspace/KeyboardWalk.cpp workspace/KeyboardWalk.hpp
    workspace/ScreenContrast.cpp workspace/ScreenContrast.hpp
    workspace/KindWords.cpp workspace/KindWords.hpp
    workspace/RowMenus.cpp workspace/RowMenus.hpp
    workspace/WindowWords.cpp workspace/WindowWords.hpp
    device/ValueLimitsCheck.cpp device/ValueLimitsCheck.hpp
    device/EndpointSelectionUi.cpp device/EndpointSelectionUi.hpp
    device/EndpointSelectionCheck.cpp device/EndpointSelectionCheck.hpp
    recording/RecordingWindowCheck.cpp recording/RecordingWindowCheck.hpp
    files/ProjectFiles.cpp files/ProjectFiles.hpp
    files/WriteQuestions.cpp files/WriteQuestions.hpp
    files/FileQuestions.cpp files/FileQuestions.hpp
    files/FileMenus.cpp files/FileMenus.hpp
    files/ViewerTabs.cpp files/ViewerTabs.hpp
    project/ProjectWorkflow.cpp project/ProjectWorkflow.hpp
    project/ProjectPresentationCheck.cpp project/ProjectPresentationCheck.hpp
    project/ChangedDescriptor.cpp project/ChangedDescriptor.hpp
    project/ProjectCloseCheck.cpp project/ProjectCloseCheck.hpp
    project/ProjectDataCheck.cpp project/ProjectDataCheck.hpp
    project/RecentDoubleClick.cpp project/RecentDoubleClick.hpp
    program/ClientCheck.cpp program/ClientCheck.hpp program/FakeComputer.hpp
    program/ProgramChecks.cpp program/ProgramChecks.hpp program/Devices.cpp
    NativeWarnings.hpp)
# WideValues writes a values file with the SDK's own writer. QmlPrivate is for
# the checks alone: they read the engine's count of creations in progress.
find_package(Qt6 6.12 REQUIRED COMPONENTS QmlPrivate)
target_link_libraries(telemetry-qt-client-checks PRIVATE
    telemetry_qt_client_lib
    Telemetry::core
    Telemetry::resource_adapter
    Qt6::Test
    Qt6::QmlPrivate)
# They put a computer without a serial port in the place of this one, which the
# SDK keeps for checks.
target_include_directories(telemetry-qt-client-checks PRIVATE "${telemetrysdk_SOURCE_DIR}/lib")
qt_import_qml_plugins(telemetry-qt-client-checks)
# A project as the released 1.6.0 saved it, for --viewer-tabs-check.
target_compile_definitions(telemetry-qt-client-checks PRIVATE
    CLIENT_SAVED_1_6_0="${CMAKE_CURRENT_SOURCE_DIR}/files/saved-by-1.6.0"
    CLIENT_UX_SOURCE="${telemetryux_SOURCE_DIR}")

# The checks' QML scenes, each a resource of the programs that load it.
set(history_content_fixture recording/HistoryContentFixture.qml)
set(history_multi_fixture recording/MultiHistoryWindowFixture.qml)
set(details_ui_fixture device/DetailsWindowFixture.qml)

# Storage checks have their own QtCore event loop and no window/device.
qt_add_executable(telemetry-project-state-checks project/ProjectStateCheck.cpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-project-state-checks PRIVATE ../app)
target_link_libraries(telemetry-project-state-checks PRIVATE TelemetryUX::recording Qt6::Core)
add_test(NAME project-state COMMAND telemetry-project-state-checks)
# Projects from before the project file: the one-way conversion, with a real
# recording past MAX_PATH read again through RecordedTraces.
qt_add_executable(telemetry-project-migration-checks project/ProjectMigrationCheck.cpp recording/MultiHistoryFixture.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp)
target_include_directories(telemetry-project-migration-checks PRIVATE ../app)
target_compile_features(telemetry-project-migration-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-migration-checks PRIVATE TelemetryUX::qml_recording TelemetryUX::qt_connection Qt6::Core Qt6::Sql)
add_test(NAME project-migration COMMAND telemetry-project-migration-checks)
qt_add_executable(telemetry-project-import-checks project/ProjectImportCheck.cpp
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
qt_add_executable(telemetry-project-copy-checks project/ProjectCopyCheck.cpp recording/MultiHistoryFixture.hpp
    ../app/project/ProjectCopy.cpp ../app/project/ProjectCopy.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp)
target_include_directories(telemetry-project-copy-checks PRIVATE ../app)
target_compile_features(telemetry-project-copy-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-copy-checks PRIVATE TelemetryUX::qml_recording TelemetryUX::qt_connection Qt6::Core Qt6::Concurrent Qt6::Sql)
add_test(NAME project-copy COMMAND telemetry-project-copy-checks)
# Where a new project would go: the disk asked once the typing rests, off the thread.
qt_add_executable(telemetry-project-plan-checks project/ProjectPlanCheck.cpp
    ../app/AskApart.hpp
    ../app/project/ProjectPlan.cpp ../app/project/ProjectPlan.hpp
    ../app/project/ProjectCopy.cpp ../app/project/ProjectCopy.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-project-plan-checks PRIVATE ../app)
target_compile_features(telemetry-project-plan-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-project-plan-checks PRIVATE TelemetryUX::recording Qt6::Core Qt6::Concurrent)
add_test(NAME project-plan COMMAND telemetry-project-plan-checks)
# One list of recent projects for every window, a drive that does not answer.
qt_add_executable(telemetry-recent-projects-checks project/RecentProjectsCheck.cpp
    ../app/AskApart.hpp
    ../app/project/RecentProjects.cpp ../app/project/RecentProjects.hpp)
target_include_directories(telemetry-recent-projects-checks PRIVATE ../app)
target_compile_features(telemetry-recent-projects-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-recent-projects-checks PRIVATE Qt6::Core)
add_test(NAME recent-projects COMMAND telemetry-recent-projects-checks)
# "Your own Qt program" without its window, over folders made for it. run_all.py gives it a Python
# besides, for the real create_project.py; here that part looks only at what goes along.
qt_add_executable(telemetry-own-program-checks
    program/ProgramChecksMain.cpp
    program/ProgramChecks.cpp program/ProgramChecks.hpp
    program/FakeComputer.hpp
    program/Devices.cpp
    program/SourceCheck.cpp
    program/NeedsCheck.cpp
    program/MakerCheck.cpp
    program/OwnProgramsCheck.cpp
    program/ScriptCheck.cpp
    program/FollowCheck.cpp)
target_link_libraries(telemetry-own-program-checks PRIVATE telemetry_qt_client_lib telemetry_demo_device_lib Telemetry::core Qt6::Core)
qt_import_qml_plugins(telemetry-own-program-checks)
# The version that a program which is made asks for is the library's: said there alone.
file(STRINGS "${PROJECT_SOURCE_DIR}/third-party/telemetry-ux/VERSION" checks_ux_version LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/third-party/telemetry-ux/VERSION")
foreach(each IN ITEMS telemetry-own-program-checks telemetry-qt-client-checks)
    target_compile_definitions(${each} PRIVATE CHECKS_UX_VERSION="${checks_ux_version}")
endforeach()
add_test(NAME own-program COMMAND telemetry-own-program-checks)

# The recording store's and reader's own checks are telemetry-ux's, where they are.
qt_add_executable(telemetry-watch-recording-checks recording/WatchRecordingCheck.cpp
    ../app/recording/WatchRecording.cpp ../app/recording/WatchRecording.hpp
    ../app/recording/ProjectTraces.cpp ../app/recording/ProjectTraces.hpp
    ../app/recording/ProjectRecordings.cpp ../app/recording/ProjectRecordings.hpp
    ../app/project/ProjectState.cpp ../app/project/ProjectState.hpp
    ../app/project/ProjectMigration.cpp ../app/project/ProjectMigration.hpp)
target_include_directories(telemetry-watch-recording-checks PRIVATE ../app)
target_compile_features(telemetry-watch-recording-checks PRIVATE cxx_std_20)
target_link_libraries(telemetry-watch-recording-checks PRIVATE TelemetryUX::qml_recording
    TelemetryUX::qt_connection
    telemetry_demo_device_lib
    telemetry_demo_load_profile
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
qt_add_executable(telemetry-recorded-traces-checks recording/RecordedTracesCheck.cpp recording/MultiHistoryFixture.hpp
    recording/FullListsFixture.hpp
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
    recording/HistoryContentCheck.cpp recording/MultiHistoryFixture.hpp recording/FullListsFixture.hpp recording/LiveRunFixture.hpp
    NativeWarnings.hpp)
qt_add_resources(telemetry-history-content-checks history-content-fixture
    PREFIX "/" BASE recording FILES ${history_content_fixture})
target_link_libraries(telemetry-history-content-checks PRIVATE
    telemetry_qt_client_lib
    Qt6::Test
    Qt6::Sql
    Qt6::QmlPrivate)
qt_import_qml_plugins(telemetry-history-content-checks)
add_test(NAME history-content COMMAND telemetry-history-content-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-content")

# The multiseries journey reads a real project SQLite database through the
# production RecordedTraces and QML, rather than substituting a controller stub.
qt_add_executable(telemetry-history-multi-checks
    recording/MultiHistoryWindowCheck.cpp recording/MultiHistoryFixture.hpp NativeWarnings.hpp)
qt_add_resources(telemetry-history-multi-checks history-multi-fixture
    PREFIX "/" BASE recording FILES ${history_multi_fixture})
target_link_libraries(telemetry-history-multi-checks PRIVATE
    telemetry_qt_client_lib
    Qt6::Test
    Qt6::Sql)
qt_import_qml_plugins(telemetry-history-multi-checks)
add_test(NAME history-multi COMMAND telemetry-history-multi-checks
    "${CMAKE_CURRENT_BINARY_DIR}/history-multi")

# The reusable Details panel runs over a real Session/device with the client's
# actual control style, including compact and horizontally scrolled layouts.
qt_add_executable(telemetry-details-ui-checks device/DetailsUiCheck.cpp NativeWarnings.hpp)
qt_add_resources(telemetry-details-ui-checks details-ui-fixture
    PREFIX "/" BASE device FILES ${details_ui_fixture})
target_link_libraries(telemetry-details-ui-checks PRIVATE
    telemetry_qt_client_lib
    telemetry_demo_device_lib
    Qt6::Test)
qt_import_qml_plugins(telemetry-details-ui-checks)
add_test(NAME details-ui COMMAND telemetry-details-ui-checks
    "${CMAKE_CURRENT_BINARY_DIR}/details-ui")

# Trend's Follow measured: a live recording read through the production
# RecordedTraces and window. A measurement, not a check: not in CTest or run_all.
qt_add_executable(telemetry-history-measure recording/HistoryMeasure.cpp)
qt_add_resources(telemetry-history-measure history-measure-fixture
    PREFIX "/" BASE recording FILES ${history_multi_fixture})
target_link_libraries(telemetry-history-measure PRIVATE
    telemetry_qt_client_lib
    Qt6::Sql)
qt_import_qml_plugins(telemetry-history-measure)

# Which models of the emulated device list /telemetry/modbus.bin: Basic its map,
# Rich and Large none (a map not declared has no file). A real localhost device
# and session, no window.
qt_add_executable(telemetry-demo-modbus-file-checks DemoModbusFileCheck.cpp)
target_link_libraries(telemetry-demo-modbus-file-checks PRIVATE
    telemetry_qt_client_lib
    telemetry_demo_device_lib
    Qt6::Core)
add_test(NAME demo-modbus-file COMMAND telemetry-demo-modbus-file-checks)

# The emulated device keeps producing while the GUI thread is busy: its own
# simulated Counter advances through a 500 ms stall of this thread.
qt_add_executable(telemetry-demo-thread-checks DemoDeviceThreadCheck.cpp)
target_link_libraries(telemetry-demo-thread-checks PRIVATE
    telemetry_qt_client_lib
    telemetry_demo_device_lib
    Qt6::Core)
add_test(NAME demo-thread COMMAND telemetry-demo-thread-checks)

# The Serial method: its settings, its form, and a whole session in the window,
# over ports inside the process with the pace of a real line. These are the SDK's
# bench, with the emulated device behind them; the port, its words and the list of
# the ports are checked there.
if(TELEMETRY_CLIENT_SERIAL)
    set(serial_bench "${telemetrysdk_SOURCE_DIR}/tests/serial_port/bench")
    qt_add_executable(telemetry-serial-checks
        serial/SerialChecks.cpp
        serial/Checks.cpp serial/Checks.hpp
        serial/EmulatedBench.hpp
        "${serial_bench}/SerialLine.cpp" "${serial_bench}/SerialLine.hpp"
        "${serial_bench}/SerialPeer.cpp" "${serial_bench}/SerialPeer.hpp"
        "${serial_bench}/SerialBench.cpp" "${serial_bench}/SerialBench.hpp"
        serial/MethodCheck.cpp
        serial/FormCheck.cpp
        serial/SessionCheck.cpp
        serial/SlowLinkCheck.cpp
        serial/BoardCheck.cpp
        NativeWarnings.hpp)
    # The device's end speaks the SDK's serial profile through the sources the
    # SDK keeps: its COBS endpoint is the board's.
    target_include_directories(telemetry-serial-checks PRIVATE
        "${telemetrysdk_SOURCE_DIR}/tests/serial_port"
        "${telemetrysdk_SOURCE_DIR}/lib"
        "${telemetrysdk_SOURCE_DIR}/lib/delegate"
        "${COBS_ROOT}/src")
    target_link_libraries(telemetry-serial-checks PRIVATE
        telemetry_qt_client_lib
        telemetry_demo_device_lib
        Qt6::Test)
    qt_import_qml_plugins(telemetry-serial-checks)
    add_test(NAME serial-method COMMAND telemetry-serial-checks method)
    add_test(NAME serial-form COMMAND telemetry-serial-checks form)
    add_test(NAME serial-offer COMMAND telemetry-serial-checks offer)
    add_test(NAME serial-session COMMAND telemetry-serial-checks session)
    add_test(NAME serial-pushes COMMAND telemetry-serial-checks pushes)
    add_test(NAME serial-slow COMMAND telemetry-serial-checks slow)
    set_tests_properties(serial-method serial-form serial-offer serial-session serial-pushes serial-slow PROPERTIES
        TIMEOUT 300)
endif()

# "Your own Qt program" over stand-ins of its models: its words, its keys and
# its widths, without a device, a script or a disk.
set(own_program_fixture program/WindowFixture.qml)
qt_add_executable(telemetry-own-program-window-checks program/WindowCheck.cpp program/StandInRows.hpp)
qt_add_resources(telemetry-own-program-window-checks own-program-fixture PREFIX "/" BASE program FILES ${own_program_fixture})
target_compile_definitions(telemetry-own-program-window-checks PRIVATE
    OWN_PROGRAM_PAGE="${telemetryux_SOURCE_DIR}/doc/YourDeviceIn15Minutes.md")
target_link_libraries(telemetry-own-program-window-checks PRIVATE telemetry_qt_client_lib Qt6::Test)
qt_import_qml_plugins(telemetry-own-program-window-checks)
add_test(NAME own-program-window COMMAND telemetry-own-program-window-checks -platform offscreen)

# Every one of them, and each to come: not the list of device names of whoever runs it.
get_property(client_checks DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(client_check IN LISTS client_checks)
    get_target_property(client_check_type ${client_check} TYPE)
    if(client_check_type STREQUAL "EXECUTABLE")
        target_sources(${client_check} PRIVATE OwnNames.cpp)
    endif()
endforeach()

# Qt Creator shows the files as they lie on the disk: every target of this
# directory by its own sources. Sources of ../app belong to app/ and the
# generated ones to the build.
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    ${history_content_fixture} ${history_multi_fixture} ${details_ui_fixture} ${write_to_device_fixture} ${own_program_fixture})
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
