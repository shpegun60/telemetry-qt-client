# telemetry-sdk and telemetry-ux, pinned by the client's Git submodules.
# To build against local checkouts instead (while changing a library too):
#   -DFETCHCONTENT_SOURCE_DIR_TELEMETRYSDK=<path to telemetry-sdk>
#   -DFETCHCONTENT_SOURCE_DIR_TELEMETRYUX=<path to telemetry-ux>
# Nothing is taken from a sibling folder implicitly: a build uses either the
# third-party submodules or the checkouts it was told to use.
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/ThirdParty.cmake")

# What the client needs from each library. Defaults only: a value already in the
# cache (set by the user) is kept.
set(TELEMETRY_COMPONENTS "qt_connection;qt_device_server;resource_adapter;modbus_server" CACHE STRING
    "telemetry-sdk components: the Qt session, the TCP port and profile the emulated device is served through, its files, its Modbus map")
# A build directory configured by an earlier client has the shorter list
# cached: add what the program itself needs, once, keeping whatever else the
# user listed.
set(_client_components qt_connection qt_device_server resource_adapter modbus_server)
if(TELEMETRY_CLIENT_SERIAL)
    list(APPEND _client_components qt_serial_transport)
endif()
foreach(_needed IN LISTS _client_components)
    if(NOT _needed IN_LIST TELEMETRY_COMPONENTS)
        list(APPEND TELEMETRY_COMPONENTS ${_needed})
        set(TELEMETRY_COMPONENTS "${TELEMETRY_COMPONENTS}" CACHE STRING
            "telemetry-sdk components: the Qt session, the TCP port and profile the emulated device is served through, its files, its Modbus map" FORCE)
    endif()
endforeach()
set(TELEMETRY_UX_BUILD_INSPECTOR OFF CACHE BOOL "telemetry-ux: the Inspector example")
set(TELEMETRY_UX_BUILD_CONFIGURATOR ON CACHE BOOL "telemetry-ux: the panels")
set(TELEMETRY_UX_BUILD_QT_CONNECTION ON CACHE BOOL "telemetry-ux: the session binding")
set(TELEMETRY_UX_BUILD_RECORDING ON CACHE BOOL "telemetry-ux: recordings")

# The serial transport frames with COBS; a build without it
# (TELEMETRY_CLIENT_SERIAL=OFF) neither initializes nor compiles COBS. An
# explicit COBS_ROOT retains precedence over the client's qualified submodule.
if(qt_serial_transport IN_LIST TELEMETRY_COMPONENTS)
    if(NOT DEFINED COBS_ROOT OR "${COBS_ROOT}" STREQUAL "")
        telemetry_client_dependency_source(_cobs_source third-party/COBS "" "")
        set(COBS_ROOT "${_cobs_source}" CACHE PATH
            "COBS source checkout used privately by the optional serial transport" FORCE)
    endif()
endif()

telemetry_client_dependency_source(_sdk_source third-party/telemetry-sdk
    FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK TELEMETRY_SDK_GIT_TAG)
telemetry_client_dependency_source(_ux_source third-party/telemetry-ux
    FETCHCONTENT_SOURCE_DIR_TELEMETRYUX TELEMETRY_UX_GIT_TAG)

# Each library builds in a short directory (sdk/, ux/) rather than the default
# _deps/<name>-build/: its deepest files sit close to the Windows path limit,
# see BuildPathLength.cmake.
FetchContent_Declare(TelemetrySDK
    SOURCE_DIR "${_sdk_source}"
    BINARY_DIR ${CMAKE_BINARY_DIR}/sdk)
FetchContent_Declare(TelemetryUX
    SOURCE_DIR "${_ux_source}"
    BINARY_DIR ${CMAKE_BINARY_DIR}/ux)
FetchContent_MakeAvailable(TelemetrySDK TelemetryUX)
