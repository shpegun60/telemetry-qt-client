# The client's checks: one executable that drives the real window, and the
# Python drivers beside it that start the windowless emulated device.
qt_add_executable(telemetry-qt-client-checks checks.cpp SmokeTest.cpp SmokeTest.hpp
    Lifecycle.cpp Lifecycle.hpp Watchlist.cpp Watchlist.hpp Batch.cpp Batch.hpp
    WideValues.cpp WideValues.hpp FilesOnly.cpp FilesOnly.hpp Perspectives.cpp Perspectives.hpp
    CommandPalette.cpp CommandPalette.hpp)
# WideValues writes a values file with the SDK's own writer.
target_link_libraries(telemetry-qt-client-checks PRIVATE telemetry_qt_client_app
    Telemetry::core Telemetry::resource_adapter)
qt_import_qml_plugins(telemetry-qt-client-checks)
