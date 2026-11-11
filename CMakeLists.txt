# Telemetry Client: the universal Qt client over the Telemetry SDK and UX
# libraries. Open this file in Qt Creator with a Qt 6.4+ desktop kit and Run.
cmake_minimum_required(VERSION 3.21)
project(TelemetryQtClient VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)
# KDDockWidgets links Qt's private targets. Qt 6.10 ships them as packages of
# their own, and one not found here, at the top, makes every executable warn
# "GuiPrivate ... mentioned as a dependency ... but not declared". Qt 6.4 has
# no such packages and defines the targets itself, hence optional.
# Their "tied to this specific Qt module build version" warning is expected:
# KDDockWidgets is built statically, in this build, against this same Qt. It
# stays a normal variable here, so KDDockWidgets' own find in its subdirectory
# sees it. The cost: a private module that telemetry-sdk or telemetry-ux starts
# using later is not announced either.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate QuickPrivate)

option(TELEMETRY_CLIENT_EMULATED_DEVICE
    "Build the emulated device into the client (it appears in the device list)" ON)
option(TELEMETRY_CLIENT_BUILD_CHECKS
    "Build the client's checks and the windowless emulated device they use" ON)

# A build directory too long for Windows stops here, before any download.
include(cmake/BuildPathLength.cmake)
# The libraries (telemetry-sdk, telemetry-ux) and the docking (KDDockWidgets).
include(cmake/TelemetryDeps.cmake)
include(cmake/KDDockWidgets.cmake)

qt_standard_project_setup(REQUIRES 6.4)
# The program, its checks and the windowless device land side by side.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

if(TELEMETRY_CLIENT_EMULATED_DEVICE OR TELEMETRY_CLIENT_BUILD_CHECKS)
    add_subdirectory(demo-device)
endif()
add_subdirectory(app)
if(TELEMETRY_CLIENT_BUILD_CHECKS)
    enable_testing()
    add_subdirectory(tests)
endif()
