# Windows: the compiler cannot open a path longer than 259 characters
# (MAX_PATH), and MinGW's GCC ignores the system's long-path setting. A build
# directory that is too long therefore fails in the middle of the build, with
# "opening dependency file ...: No such file or directory". This stops at
# configuration instead and says what to do.
#
# The limit is CMake's own for an object file (CMAKE_OBJECT_PATH_MAX, 250 on
# Windows), which leaves room for the ".d" and temporary files the compiler
# writes beside it: within it CMake places every object without a warning.
# That is the slack: 9 characters below what the compiler itself can open.
#
# The deepest object, relative to the build directory, that CMake cannot
# shorten: telemetry-ux's QML resource initialiser. (CMake turns a long folder
# under "<target>.dir/" into a 32-digit hash when that helps; this one's folder
# is shorter than a hash.) tests/check_build_paths.py, run by run_all.py,
# measures a build's build.ninja and fails when a library has made an object
# deeper than this record.
set(TELEMETRY_CLIENT_DEEPEST_OBJECT
    "ux/lib/qml/Telemetry/UX/CMakeFiles/telemetry_ux_configurator_resources_2.dir/.qt/rcc/qrc_telemetry_ux_configurator_raw_qml_0_init.cpp.obj")

if(CMAKE_HOST_WIN32)
    set(_client_object_max 250)
    if(CMAKE_OBJECT_PATH_MAX)
        set(_client_object_max ${CMAKE_OBJECT_PATH_MAX})
    endif()
    string(LENGTH "${CMAKE_BINARY_DIR}" _client_dir_length)
    string(LENGTH "${TELEMETRY_CLIENT_DEEPEST_OBJECT}" _client_deepest_length)
    # CMake measures an object's directory with a trailing "/./": 3 characters
    # where the path itself has 1.
    math(EXPR _client_budget "${_client_object_max} - 3 - ${_client_deepest_length}")
    if(_client_dir_length GREATER _client_budget)
        message(FATAL_ERROR
            "The build directory is ${_client_dir_length} characters long:\n"
            "  ${CMAKE_BINARY_DIR}\n"
            "The build writes files more than ${_client_deepest_length} characters below it, "
            "and on Windows the compiler cannot open a path longer than 259 characters, so the "
            "build would fail with \"opening dependency file ...: No such file or directory\".\n"
            "Choose a build directory of at most ${_client_budget} characters. "
            "The project's Desktop Debug/Release CMake presets use short directories "
            "build/qt612-debug and build/qt612-release inside this folder. "
            "For an existing Qt Creator configuration: Projects > Build > Build directory. "
            "Use a fresh short directory when changing the Qt kit or compiler; "
            "an old CMake cache keeps its original toolchain.")
    endif()
endif()
