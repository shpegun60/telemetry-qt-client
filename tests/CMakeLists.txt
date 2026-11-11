# The client's checks: one executable that drives the real window, and the
# Python drivers beside it that start the windowless emulated device.
qt_add_executable(telemetry-qt-client-checks checks.cpp SmokeTest.cpp SmokeTest.hpp
    Lifecycle.cpp Lifecycle.hpp Watchlist.cpp Watchlist.hpp Batch.cpp Batch.hpp)
target_link_libraries(telemetry-qt-client-checks PRIVATE telemetry_qt_client_app)
qt_import_qml_plugins(telemetry-qt-client-checks)
