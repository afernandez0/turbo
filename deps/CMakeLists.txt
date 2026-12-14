# 'find_package' exports information through environment variables.
# So, for this to work properly, this file has to be imported with 'include'
# rather than 'add_subdirectory'.

function(turbo_find_library name header)
    find_library(${name}_LIB ${name})
    if (NOT ${name}_LIB)
        message(FATAL_ERROR "Library '${name}' not found")
    else()
        message(STATUS "Found '${name}': ${${name}_LIB}")
    endif()
    find_path(${name}_INCLUDE ${header})
    if (NOT ${name}_INCLUDE)
        message(FATAL_ERROR "'${name}' development headers not found")
    endif()
    add_library(${name} INTERFACE)
    target_link_libraries(${name} INTERFACE ${${name}_LIB})
    target_include_directories(${name} INTERFACE ${${name}_INCLUDE})
endfunction()

if (TURBO_USE_SYSTEM_TVISION)
    find_package(tvision CONFIG REQUIRED)
    add_library(tvision ALIAS tvision::tvision)
    get_target_property(_TVISION tvision LOCATION)
    message(STATUS "Found 'tvision': ${_TVISION}")
else()
    # Fixes to Turbo Vision that are not upstream yet ('patches/tvision-*.patch').
    # They are applied to the submodule's working tree, unless they already are.
    find_package(Git REQUIRED)
    file(GLOB TURBO_TVISION_PATCHES "${CMAKE_CURRENT_LIST_DIR}/patches/tvision-*.patch")
    foreach(patch ${TURBO_TVISION_PATCHES})
        get_filename_component(patchName "${patch}" NAME)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${patch}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/tvision"
            RESULT_VARIABLE alreadyApplied
            OUTPUT_QUIET ERROR_QUIET
        )
        if (NOT alreadyApplied EQUAL 0)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" apply "${patch}"
                WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/tvision"
                RESULT_VARIABLE result
            )
            if (NOT result EQUAL 0)
                message(FATAL_ERROR "Cannot apply '${patchName}' to deps/tvision. "
                                    "If Turbo Vision was updated, the patch may need to be updated or removed.")
            endif()
            message(STATUS "Applied '${patchName}' to deps/tvision")
        endif()
    endforeach()

    set(TV_OPTIMIZE_BUILD ${TURBO_OPTIMIZE_BUILD})
    set(TV_BUILD_TESTS ${TURBO_BUILD_TESTS})
    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/tvision" EXCLUDE_FROM_ALL)
endif()

# nlohmann/json (header-only).

add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json SYSTEM INTERFACE "${CMAKE_CURRENT_LIST_DIR}/json/single_include")

# Terminal emulation (Window > Open Terminal): tvterm-core, by Turbo Vision's
# author, and libvterm, from the 'deps/tvterm' submodule. tvterm-core is built
# here, against the Turbo Vision above, rather than through tvterm's own CMake
# project, which brings its own copy of Turbo Vision.

if (NOT WIN32)
    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/tvterm/deps/vterm" EXCLUDE_FROM_ALL)
    file(GLOB TURBO_TVTERM_CORE_SRC "${CMAKE_CURRENT_LIST_DIR}/tvterm/source/tvterm-core/*.cc")
    add_library(tvterm-core STATIC EXCLUDE_FROM_ALL ${TURBO_TVTERM_CORE_SRC})
    target_compile_features(tvterm-core PRIVATE cxx_std_17)
    target_include_directories(tvterm-core PUBLIC "${CMAKE_CURRENT_LIST_DIR}/tvterm/include")
    find_library(TURBO_UTIL_LIB util)
    find_package(Threads REQUIRED)
    target_link_libraries(tvterm-core PUBLIC tvision vterm Threads::Threads)
    if (TURBO_UTIL_LIB)
        target_link_libraries(tvterm-core PUBLIC ${TURBO_UTIL_LIB})
    endif()
endif()
