# Docking: KDDockWidgets (KDAB) at a pinned commit, built statically into the
# program with its Qt Quick frontend, so it needs no QML import path or DLL.
# The first configuration downloads it; to use a local copy instead, set
# FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS=<its source directory>.
# KDDockWidgets is GPL-2.0-only/GPL-3.0-only or commercial; see README.md.
include(FetchContent)
set(KDDockWidgets_FRONTENDS "qtquick" CACHE STRING "KDDockWidgets frontends")
set(KDDockWidgets_STATIC ON CACHE BOOL "Build KDDockWidgets statically")
set(KDDockWidgets_QT6 ON CACHE BOOL "Build KDDockWidgets against Qt 6")
set(KDDockWidgets_EXAMPLES OFF CACHE BOOL "KDDockWidgets examples")
set(KDDockWidgets_TESTS OFF CACHE BOOL "KDDockWidgets tests")
set(KDDockWidgets_DOCS OFF CACHE BOOL "KDDockWidgets documentation")
FetchContent_Declare(KDDockWidgets
    GIT_REPOSITORY https://github.com/KDAB/KDDockWidgets.git
    GIT_TAG 674f28453219dddedafd4b8f33cf094e8e546be3 # v2.5.1
    BINARY_DIR ${CMAKE_BINARY_DIR}/kdd) # short: see BuildPathLength.cmake
FetchContent_MakeAvailable(KDDockWidgets)
