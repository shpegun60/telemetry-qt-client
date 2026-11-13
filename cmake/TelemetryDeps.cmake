# telemetry-sdk and telemetry-ux, fetched from GitHub at the revisions below.
# To build against local checkouts instead (while changing a library too):
#   -DFETCHCONTENT_SOURCE_DIR_TELEMETRYSDK=<path to telemetry-sdk>
#   -DFETCHCONTENT_SOURCE_DIR_TELEMETRYUX=<path to telemetry-ux>
# Nothing is taken from a sibling folder implicitly: a build uses either the
# pinned revisions or the checkouts it was told to use.
include(FetchContent)

# The qualified pair for this client. Explicit cache values and local-source
# overrides remain available when developing either library.
set(TELEMETRY_SDK_GIT_TAG "d2f4aa7f22ee0c0ad138b7d3bffc19683384ef2d" CACHE STRING
    "telemetry-sdk tag or commit")
set(TELEMETRY_UX_GIT_TAG "bb1e0edd57954f4df47444b93a6b954abf86dc4a" CACHE STRING
    "telemetry-ux tag or commit")

# What the client needs from each library. Defaults only: a value already in the
# cache (set by the user) is kept.
set(TELEMETRY_COMPONENTS "qt_connection;tcp_encoded_profile;resource_adapter" CACHE STRING
    "telemetry-sdk components: the Qt session, the TCP profile the emulated device serves, its files")
# A build directory configured before the emulated device served its identity
# file has the shorter list cached: add what the program itself needs, once,
# keeping whatever else the user listed.
foreach(_needed qt_connection tcp_encoded_profile resource_adapter)
    if(NOT _needed IN_LIST TELEMETRY_COMPONENTS)
        list(APPEND TELEMETRY_COMPONENTS ${_needed})
        set(TELEMETRY_COMPONENTS "${TELEMETRY_COMPONENTS}" CACHE STRING
            "telemetry-sdk components: the Qt session, the TCP profile the emulated device serves, its files" FORCE)
    endif()
endforeach()
set(TELEMETRY_UX_BUILD_INSPECTOR OFF CACHE BOOL "telemetry-ux: the Inspector example")
set(TELEMETRY_UX_BUILD_CONFIGURATOR ON CACHE BOOL "telemetry-ux: the panels")
set(TELEMETRY_UX_BUILD_QT_CONNECTION ON CACHE BOOL "telemetry-ux: the session binding")

# Each library builds in a short directory (sdk/, ux/) rather than the default
# _deps/<name>-build/: its deepest files sit close to the Windows path limit,
# see BuildPathLength.cmake.
FetchContent_Declare(TelemetrySDK
    GIT_REPOSITORY https://github.com/shpegun60/telemetry-sdk.git
    GIT_TAG ${TELEMETRY_SDK_GIT_TAG}
    BINARY_DIR ${CMAKE_BINARY_DIR}/sdk)
FetchContent_Declare(TelemetryUX
    GIT_REPOSITORY https://github.com/shpegun60/telemetry-ux.git
    GIT_TAG ${TELEMETRY_UX_GIT_TAG}
    BINARY_DIR ${CMAKE_BINARY_DIR}/ux)
FetchContent_MakeAvailable(TelemetrySDK TelemetryUX)
