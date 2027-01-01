# The libraries from outside, built as a small project of their own and written to libraries.cmake
# in its build folder, which our build includes to have them already compiled.
cmake_minimum_required(VERSION 3.28)
project(libraries LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# We have no C++ modules, and CMake would otherwise read every file once to look for them.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
# Debug information goes into each object (/Z7), so an archive holds all of its own. With /Zi it
# only points at a .pdb beside the objects.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

include(${CMAKE_CURRENT_LIST_DIR}/../deps.cmake)

# Everything our build links, and what those link in turn, as export leaves nothing to be found.
# slang and dxc aren't here, as they come already built. Nor is SDL3_Headers, which SDL3-static
# needs: SDL exports it itself, and CMake refuses SDL's own export of SDL3-static when it's in two.
# Whoever includes our file includes _deps/sdl-build/SDL3headersTargets.cmake first.
set(libraries
    flecs_static
    yyjson
    httplib
    enkiTS
    doctest
    TracyClient
    DirectX-Headers
    DirectX-Guids
    nvrhi
    nvrhi_d3d12
    SDL3-static
    simdjson
    simdutf
    fastgltf
    imgui)

# Most were declared EXCLUDE_FROM_ALL, so a plain build of this project would pass them by.
add_custom_target(libraries ALL)
add_dependencies(libraries ${libraries})

export(TARGETS ${libraries} FILE ${CMAKE_BINARY_DIR}/libraries.cmake)
