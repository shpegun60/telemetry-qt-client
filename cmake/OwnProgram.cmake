# The scripts behind "Your own Qt program" go along with the client: the folder own-program beside
# the program. What makes the programs is the UX library's create_project.py; what reads a device's
# description, and sets up Python, is the SDK's. All of it is plain Python that needs nothing
# installed. The folder is a part of the client: whoever gives the client to others gives it too.
#
# It is made anew whenever one of its files changed, so a file that moved leaves nothing behind.
set(own_program_dir "${CMAKE_BINARY_DIR}/own-program")
set(own_program_files)
function(own_program_take from)
    foreach(pattern IN LISTS ARGN)
        file(GLOB found CONFIGURE_DEPENDS RELATIVE "${from}" "${from}/${pattern}")
        if(NOT found)
            message(FATAL_ERROR "\"Your own Qt program\" needs ${from}/${pattern}, which is not there.")
        endif()
        foreach(file IN LISTS found)
            list(APPEND own_program_files "${from}|${file}")
        endforeach()
    endforeach()
    set(own_program_files "${own_program_files}" PARENT_SCOPE)
endfunction()
own_program_take("${telemetryux_SOURCE_DIR}"
    tools/create_project.py
    tools/device_program.py
    examples/qt_device/*
    examples/qt_device/.gitignore
    examples/training_device/descriptor.bin)
own_program_take("${telemetrysdk_SOURCE_DIR}"
    tools/telemetry_codegen/*.py
    tools/telemetry_codegen/generators/*
    tools/pyserial/*
    CreateClientCode.bat
    tools/create_client_code/*.py)
list(FILTER own_program_files EXCLUDE REGEX "__pycache__")

set(own_program_list)
set(own_program_sources)
foreach(entry IN LISTS own_program_files)
    string(REPLACE "|" "/" source "${entry}")
    list(APPEND own_program_sources "${source}")
    string(APPEND own_program_list "${entry}\n")
endforeach()
# Written again only when it is another list.
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/own-program.list" CONTENT "${own_program_list}" @ONLY)
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/own-program.stamp"
    COMMAND "${CMAKE_COMMAND}" "-DLIST=${CMAKE_BINARY_DIR}/own-program.list" "-DTO=${own_program_dir}"
        -P "${CMAKE_CURRENT_LIST_DIR}/CopyOwnProgram.cmake"
    COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/own-program.stamp"
    DEPENDS ${own_program_sources} "${CMAKE_BINARY_DIR}/own-program.list" "${CMAKE_CURRENT_LIST_DIR}/CopyOwnProgram.cmake"
    COMMENT "The scripts of \"Your own Qt program\""
    VERBATIM)
add_custom_target(client_own_program ALL DEPENDS "${CMAKE_BINARY_DIR}/own-program.stamp")
set_target_properties(client_own_program PROPERTIES FOLDER "Generated")
