# Docking: KDDockWidgets (KDAB) at a pinned commit, built statically into the
# program with its Qt Quick frontend, so it needs no QML import path or DLL.
# The first configuration initializes its missing submodule; for local sources, set
# FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS=<its source directory>.
# KDDockWidgets is GPL-2.0-only/GPL-3.0-only or commercial; see README.md.
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/ThirdParty.cmake")
set(KDDockWidgets_FRONTENDS "qtquick" CACHE STRING "KDDockWidgets frontends")
set(KDDockWidgets_STATIC ON CACHE BOOL "Build KDDockWidgets statically")
set(KDDockWidgets_QT6 ON CACHE BOOL "Build KDDockWidgets against Qt 6")
set(KDDockWidgets_EXAMPLES OFF CACHE BOOL "KDDockWidgets examples")
set(KDDockWidgets_TESTS OFF CACHE BOOL "KDDockWidgets tests")
set(KDDockWidgets_DOCS OFF CACHE BOOL "KDDockWidgets documentation")
telemetry_client_dependency_source(_kdd_source third-party/KDDockWidgets
    FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS "")
FetchContent_Declare(KDDockWidgets
    SOURCE_DIR "${_kdd_source}"
    BINARY_DIR ${CMAKE_BINARY_DIR}/kdd) # short: see BuildPathLength.cmake
FetchContent_MakeAvailable(KDDockWidgets)
