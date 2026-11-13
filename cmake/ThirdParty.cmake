# Stable, independently versioned sources. CMake only initializes missing
# submodules; it never updates an existing checkout or changes its files.
include_guard(GLOBAL)

function(telemetry_client_dependency_source output relative override legacy_tag)
    set(_known
        third-party/telemetry-sdk
        third-party/telemetry-ux
        third-party/KDDockWidgets
        third-party/COBS)
    if(NOT relative IN_LIST _known)
        message(FATAL_ERROR "Unknown Telemetry dependency: ${relative}")
    endif()
    file(REAL_PATH "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." _root)
    if(relative STREQUAL "third-party/COBS")
        set(_required src/cobs/Cobs.h src/cobs/Encoder.cpp src/cobs/Decoder.cpp LICENSE)
    else()
        set(_required CMakeLists.txt)
    endif()

    # Explicit development sources need not be Git checkouts. They retain the
    # same precedence as FETCHCONTENT_SOURCE_DIR_* had with downloaded sources.
    set(_explicit_source "")
    if(NOT "${override}" STREQUAL "")
        if(DEFINED ${override})
            set(_explicit_source "${${override}}")
        endif()
    endif()
    if(NOT "${_explicit_source}" STREQUAL "")
        get_filename_component(_source "${_explicit_source}" ABSOLUTE BASE_DIR "${_root}")
        foreach(_file IN LISTS _required)
            if(NOT EXISTS "${_source}/${_file}")
                message(FATAL_ERROR "${override} must contain ${_file}: ${_source}")
            endif()
        endforeach()
        if(NOT "${legacy_tag}" STREQUAL "")
            if(DEFINED ${legacy_tag})
                message(STATUS "${legacy_tag} is ignored because ${override} selects local sources")
            endif()
        endif()
        message(STATUS "Telemetry dependency ${relative}: explicit sources ${_source}")
        set(${output} "${_source}" PARENT_SCOPE)
        return()
    endif()

    find_package(Git QUIET)
    if(NOT Git_FOUND)
        message(FATAL_ERROR
            "Git is needed to prepare ${relative}. Install Git or provide an explicit local source override.")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_root}"
        ls-files --stage -- "${relative}"
        RESULT_VARIABLE _code OUTPUT_VARIABLE _entry ERROR_VARIABLE _error
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT _code EQUAL 0 OR NOT _entry MATCHES "^160000 ([0-9a-f]+) 0\t")
        message(FATAL_ERROR
            "${relative} must be a tracked Git submodule of this client checkout. ${_error}")
    endif()
    set(_pin "${CMAKE_MATCH_1}")
    if(NOT "${legacy_tag}" STREQUAL "")
        if(DEFINED ${legacy_tag} AND NOT "${${legacy_tag}}" STREQUAL "${_pin}")
            message(FATAL_ERROR
                "${legacy_tag}=${${legacy_tag}} differs from ${relative}'s pinned commit ${_pin}. "
                "Dependency revisions now come from Git submodules. Remove that old cache entry, "
                "or select a development checkout with ${override}.")
        endif()
    endif()

    set(_source "${_root}/${relative}")
    if(NOT EXISTS "${_source}/.git")
        if(EXISTS "${_source}" AND NOT IS_DIRECTORY "${_source}")
            message(FATAL_ERROR "The dependency path is not a directory: ${_source}")
        endif()
        file(GLOB _entries LIST_DIRECTORIES TRUE "${_source}/*" "${_source}/.[!.]*")
        if(_entries)
            message(FATAL_ERROR
                "Refusing to initialize ${relative}: its directory contains files but is not an initialized submodule.")
        endif()
        message(STATUS "Initializing missing Telemetry dependency ${relative}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_root}"
            submodule update --init -- "${relative}"
            RESULT_VARIABLE _code ERROR_VARIABLE _error)
        if(NOT _code EQUAL 0 OR NOT EXISTS "${_source}/.git")
            message(FATAL_ERROR
                "Could not initialize ${relative}. Check Git/network access and retry. ${_error}")
        endif()
    endif()

    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_source}" rev-parse --show-toplevel
        RESULT_VARIABLE _code OUTPUT_VARIABLE _top ERROR_VARIABLE _error
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    file(REAL_PATH "${_source}" _expected_top)
    if(WIN32)
        string(TOLOWER "${_top}" _top)
        string(TOLOWER "${_expected_top}" _expected_top)
    endif()
    if(NOT _code EQUAL 0 OR NOT "${_top}" STREQUAL "${_expected_top}")
        message(FATAL_ERROR "${relative} is not its own Git checkout. ${_error}")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_source}" rev-parse HEAD
        RESULT_VARIABLE _code OUTPUT_VARIABLE _head ERROR_VARIABLE _error
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT _code EQUAL 0 OR NOT "${_head}" STREQUAL "${_pin}")
        message(FATAL_ERROR
            "${relative} is at ${_head}; the client pins ${_pin}. Its checkout was left unchanged. "
            "Update it deliberately with git submodule update --init -- ${relative}, "
            "or select an explicit development source override. ${_error}")
    endif()
    foreach(_file IN LISTS _required)
        if(NOT EXISTS "${_source}/${_file}")
            message(FATAL_ERROR "${relative} is missing its required ${_file}")
        endif()
    endforeach()
    execute_process(COMMAND "${GIT_EXECUTABLE}" --no-optional-locks -C "${_source}"
        status --porcelain --untracked-files=normal
        RESULT_VARIABLE _code OUTPUT_VARIABLE _dirty ERROR_VARIABLE _error
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT _code EQUAL 0)
        message(FATAL_ERROR "Cannot inspect ${relative}'s checkout. ${_error}")
    endif()
    if(NOT _dirty STREQUAL "")
        message(STATUS "Telemetry dependency ${relative}: ${_head} with local changes (preserved)")
    else()
        message(STATUS "Telemetry dependency ${relative}: ${_head}")
    endif()
    set(${output} "${_source}" PARENT_SCOPE)
endfunction()
