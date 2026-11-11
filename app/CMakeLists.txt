# The program: its window and setup (a library shared with the checks) and the
# executable the user runs.
add_library(telemetry_qt_client_app STATIC App.cpp App.hpp)
qt_add_resources(telemetry_qt_client_app "client-ui" PREFIX "/" BASE qml FILES
    qml/Main.qml qml/TrendContent.qml qml/EmulatedDeviceWindow.qml
    qml/TelemetryDark/qmldir qml/TelemetryDark/TabButton.qml)
target_include_directories(telemetry_qt_client_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(telemetry_qt_client_app PUBLIC cxx_std_20)
target_link_libraries(telemetry_qt_client_app PUBLIC TelemetryUX::qt_connection KDAB::kddockwidgets
    Qt6::Quick Qt6::QuickControls2)
if(TELEMETRY_CLIENT_EMULATED_DEVICE)
    target_link_libraries(telemetry_qt_client_app PUBLIC telemetry_demo_device)
    target_compile_definitions(telemetry_qt_client_app PUBLIC TELEMETRY_CLIENT_EMULATED_DEVICE=1)
endif()

qt_add_executable(telemetry-qt-client main.cpp)
target_link_libraries(telemetry-qt-client PRIVATE telemetry_qt_client_app)
qt_import_qml_plugins(telemetry-qt-client)
