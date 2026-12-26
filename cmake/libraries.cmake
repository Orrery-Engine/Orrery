# The libraries from outside, compiled once into a folder named after everything that goes into
# them, and linked from there by every build that would have compiled the same.

# Seconds one configure waits while another fetches and compiles. A compile took 40 minutes on a
# laptop busy with other builds.
set(lockWait 3600)

# One folder for the whole clone, in the main worktree. A copy without Git has its own.
set(clone ${CMAKE_SOURCE_DIR})
if(EXISTS ${CMAKE_SOURCE_DIR}/.git)
    find_package(Git REQUIRED)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --path-format=absolute --git-common-dir
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE gitDir
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY)
    cmake_path(GET gitDir PARENT_PATH clone)
endif()

# The sources' folder is named after the repositories, commits, addresses and hashes in deps.cmake,
# so a branch with other pins can't change the sources under a build. Nothing else in that file
# counts, comments included, as a new name costs a quarter of an hour of fetching.
file(READ ${CMAKE_CURRENT_LIST_DIR}/deps.cmake declarations)
string(REGEX REPLACE "#[^\n]*" "" pins "${declarations}")
string(REGEX MATCHALL "(GIT_REPOSITORY|GIT_TAG|URL|URL_HASH) +[^ \r\n]+" pins "${pins}")
string(SHA256 pins "${pins}")
string(SUBSTRING ${pins} 0 12 pins)
set(sources ${clone}/build/shared/${pins})

# Off unless a build asks with -DTRACY_ENABLE=ON. Said here so that a build folder with OFF saved
# and a new one with nothing saved come to the same name.
option(TRACY_ENABLE "Compile Tracy's profiling in" OFF)

# Everything handed to the libraries' project, written as the script that fills its cache. The
# folder is named from this same text, so nothing can be handed over and left out of the name.
# A variable nobody set isn't handed over, as an empty one would mean something else to CMake.
string(TOUPPER "${CMAKE_BUILD_TYPE}" buildType)
set(handed "")
foreach(variable IN ITEMS
        CMAKE_BUILD_TYPE
        CMAKE_C_COMPILER
        CMAKE_CXX_COMPILER
        CMAKE_C_FLAGS
        CMAKE_CXX_FLAGS
        CMAKE_C_FLAGS_${buildType}
        CMAKE_CXX_FLAGS_${buildType}
        CMAKE_MSVC_RUNTIME_LIBRARY
        TRACY_ENABLE)
    if(DEFINED ${variable})
        string(APPEND handed "set(${variable} [==[${${variable}}]==] CACHE STRING \"\")\n")
    endif()
endforeach()

# What else changes what comes out. cl reads CL and _CL_ by itself. file(READ) gives the same text
# whichever line endings a checkout has.
file(READ ${CMAKE_CURRENT_LIST_DIR}/libraries/CMakeLists.txt project)
string(SHA256 name "${handed}
${declarations}
${project}
${CMAKE_CXX_COMPILER_VERSION}
${CMAKE_VERSION}
$ENV{WindowsSDKVersion}
$ENV{CL}
$ENV{_CL_}")
string(SUBSTRING ${name} 0 12 name)
set(compiled ${sources}/compiled-${name})

# Nothing on our side includes these two, so without this an edited pin would go on linking the
# library compiled from the old one.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/deps.cmake
    ${CMAKE_CURRENT_LIST_DIR}/libraries/CMakeLists.txt)

message(STATUS "Libraries come from ${compiled}.")

# Two worktrees can configure at the same moment, and only one may write the shared folder. Each
# ready file says its part is all there, and is written after it.
if(NOT EXISTS ${compiled}/ready)
    message(STATUS "They aren't compiled there yet. "
        "If another worktree is fetching or compiling, this waits for it.")
    file(LOCK ${sources}/lock TIMEOUT ${lockWait} RESULT_VARIABLE locked)
    if(NOT locked STREQUAL "0")
        message(FATAL_ERROR
            "Gave up after ${lockWait} seconds waiting for another configure to finish with the "
            "libraries in ${sources}. Run this again when it has. CMake said: ${locked}")
    endif()

    # Looked for again, since whoever held the lock has probably just compiled them.
    if(NOT EXISTS ${compiled}/ready)
        file(WRITE ${compiled}/handed.cmake "${handed}")

        # With the sources all there, CMake takes them as they lie and writes nothing to them.
        # Another worktree may be compiling from them under different flags.
        set(disconnected OFF)
        if(EXISTS ${sources}/ready)
            set(disconnected ON)
        endif()

        # --fresh, as a folder left half made by another worktree was configured from its copy of
        # the project, which CMake refuses to carry on from.
        execute_process(
            COMMAND ${CMAKE_COMMAND} --fresh -G ${CMAKE_GENERATOR}
                -S ${CMAKE_CURRENT_LIST_DIR}/libraries -B ${compiled}
                -C ${compiled}/handed.cmake
                -DFETCHCONTENT_BASE_DIR=${sources}
                -DFETCHCONTENT_FULLY_DISCONNECTED=${disconnected}
            RESULT_VARIABLE failed)
        if(NOT failed STREQUAL "0")
            message(FATAL_ERROR
                "The libraries couldn't be configured in ${compiled}. What CMake said is above.")
        endif()
        file(TOUCH ${sources}/ready)

        execute_process(COMMAND ${CMAKE_COMMAND} --build ${compiled} RESULT_VARIABLE failed)
        if(NOT failed STREQUAL "0")
            message(FATAL_ERROR
                "The libraries didn't compile in ${compiled}. What the compiler said is above.")
        endif()

        # The archives hold all they need, and GitHub's cache would carry these a second time.
        file(GLOB_RECURSE leftovers ${compiled}/*.obj ${compiled}/*.pch)
        if(leftovers)
            file(REMOVE ${leftovers})
        endif()
        file(TOUCH ${compiled}/ready)
    endif()
    file(LOCK ${sources}/lock RELEASE)
endif()

# The exported file names these and brings neither. SDL exports its headers into a file of its own,
# and CMake won't have them in two.
find_package(Threads REQUIRED)
include(${compiled}/_deps/sdl-build/SDL3headersTargets.cmake)
include(${compiled}/libraries.cmake)

# The names we link by, which each library's own build makes and an export leaves out.
add_library(flecs::flecs_static ALIAS flecs_static)
add_library(httplib::httplib ALIAS httplib)
add_library(doctest::doctest ALIAS doctest)
add_library(Tracy::TracyClient ALIAS TracyClient)
add_library(fastgltf::fastgltf ALIAS fastgltf)
add_library(simdjson::simdjson ALIAS simdjson)
add_library(SDL3::SDL3 ALIAS SDL3-static)

# The shader compilers come already built and have no build of their own, so they're described
# here. Slang's own slangConfig.cmake isn't used: it saves where it found slangc in the cache, and a
# later pin would go on running the old one.
set(slang_SOURCE_DIR ${sources}/slang-src)
set(dxc_SOURCE_DIR ${sources}/dxc-src)

add_library(slang SHARED IMPORTED)
set_target_properties(slang PROPERTIES
    IMPORTED_LOCATION ${slang_SOURCE_DIR}/bin/slang.dll
    IMPORTED_IMPLIB ${slang_SOURCE_DIR}/lib/slang.lib
    INTERFACE_INCLUDE_DIRECTORIES ${slang_SOURCE_DIR}/include)

# Only its headers. Slang loads dxcompiler.dll itself.
add_library(dxc INTERFACE IMPORTED)
set_target_properties(dxc PROPERTIES INTERFACE_INCLUDE_DIRECTORIES ${dxc_SOURCE_DIR}/inc)
