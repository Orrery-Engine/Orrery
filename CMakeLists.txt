# 3.28 is the first with EXCLUDE_FROM_ALL in FetchContent_Declare.
cmake_minimum_required(VERSION 3.28)
project(orrery LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# We have no C++ modules, and CMake would otherwise read every file once to look for them. Set above
# the libraries so that theirs aren't read either.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

include(cmake/deps.cmake)

# Comes after the libraries so that only our own targets get these.
add_compile_options(/W4 /WX /permissive- /utf-8)
# CMake links with /INCREMENTAL in this build type, and a tests.exe once kept old engine code through a relink. A passing
# run on old code is the worst a build can do. The cause was never proved, and incremental linking is the likeliest.
add_link_options(/INCREMENTAL:NO)

file(GLOB_RECURSE engineFiles CONFIGURE_DEPENDS engine/*.h engine/*.cpp)
# Graphics is in render, which the hub and the command line don't link.
list(FILTER engineFiles EXCLUDE REGEX "/engine/(render|window)/")
add_library(engine STATIC ${engineFiles})
target_include_directories(engine PUBLIC engine)
# bcrypt is Windows's own, for the random bytes in windows.cpp.
target_link_libraries(engine PUBLIC flecs::flecs_static yyjson httplib::httplib enkiTS Tracy::TracyClient bcrypt)
target_link_libraries(engine PRIVATE fastgltf::fastgltf simdjson::simdjson)
target_precompile_headers(engine PRIVATE engine/pch.h)

file(GLOB_RECURSE renderFiles CONFIGURE_DEPENDS
    engine/render/*.h engine/render/*.cpp engine/window/*.h engine/window/*.cpp)
add_library(render STATIC ${renderFiles})
# delayimp is what /DELAYLOAD needs to load a DLL at its first call.
target_link_libraries(render PUBLIC engine nvrhi nvrhi_d3d12 slang dxc SDL3::SDL3 delayimp
    dxgi.lib dxguid.lib)
# A program that draws nothing in a run, such as a runner that takes no capture, then never loads
# these.
target_link_options(render INTERFACE
    /DELAYLOAD:slang.dll /DELAYLOAD:dxcompiler.dll /DELAYLOAD:d3d12.dll /DELAYLOAD:dxgi.dll)

# What Slang needs to turn a shader into DXIL, copied beside the programs. The rest of its bin
# folder is for other targets. dxil.dll isn't needed, as this dxcompiler.dll signs a shader
# itself.
set(compilers
    ${slang_SOURCE_DIR}/bin/slang.dll
    ${slang_SOURCE_DIR}/bin/slang-compiler.dll
    ${dxc_SOURCE_DIR}/bin/x64/dxcompiler.dll)
# A command for each file, and not one after each program's link, so that a build puts back a DLL
# that has gone.
foreach(dll IN LISTS compilers)
    cmake_path(GET dll FILENAME name)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/${name}
        COMMAND ${CMAKE_COMMAND} -E copy ${dll} ${CMAKE_BINARY_DIR}/${name}
        DEPENDS ${dll})
    list(APPEND copies ${CMAKE_BINARY_DIR}/${name})
endforeach()
add_custom_target(shaderCompilers DEPENDS ${copies})
add_dependencies(render shaderCompilers)

# The shaders, copied beside the programs the same way, so that a build picks up an edited one.
file(GLOB_RECURSE shaderSources CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} shaders/*)
set(shaderCopies)
foreach(file IN LISTS shaderSources)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/${file}
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/${file} ${CMAKE_BINARY_DIR}/${file}
        DEPENDS ${CMAKE_SOURCE_DIR}/${file})
    list(APPEND shaderCopies ${CMAKE_BINARY_DIR}/${file})
endforeach()
add_custom_target(shaderFiles DEPENDS ${shaderCopies})
add_dependencies(render shaderFiles)

file(GLOB_RECURSE editorFiles CONFIGURE_DEPENDS editor/*.h editor/*.cpp)
add_library(editor STATIC ${editorFiles})
# Programs include editor/session.h from the root, and the files in editor/ui include session.h by
# its name.
target_include_directories(editor PUBLIC ${CMAKE_SOURCE_DIR} PRIVATE editor)
target_link_libraries(editor PUBLIC render)

add_executable(orrery-hub apps/hub/main.cpp)
target_link_libraries(orrery-hub PRIVATE engine)
target_sources(orrery-hub PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery apps/cli/main.cpp)
target_link_libraries(orrery PRIVATE engine)
target_sources(orrery PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-run apps/runner/main.cpp)
target_link_libraries(orrery-run PRIVATE render)
target_sources(orrery-run PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-editor apps/editor/main.cpp)
target_link_libraries(orrery-editor PRIVATE editor)
target_sources(orrery-editor PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

file(GLOB_RECURSE testFiles CONFIGURE_DEPENDS tests/*.cpp)
file(GLOB_RECURSE gpuFiles CONFIGURE_DEPENDS tests/gpu/*.cpp)
list(REMOVE_ITEM testFiles ${gpuFiles})
add_executable(tests ${testFiles})
target_link_libraries(tests PRIVATE editor doctest::doctest)
target_precompile_headers(tests PRIVATE tests/pch.h)
# Every program that opens a project needs this one.
target_sources(tests PRIVATE cmake/longPaths.manifest)
# tests/together/runner.cpp starts it.
add_dependencies(tests orrery-run)
# Its cases ask for a card before main, which costs every start seconds, so they have a program.
add_executable(gpuTests ${gpuFiles})
target_link_libraries(gpuTests PRIVATE editor doctest::doctest)
target_precompile_headers(gpuTests PRIVATE tests/pch.h)

enable_testing()
add_test(NAME unit COMMAND tests)
# Each script straight in tests is a test of the built programs, which it finds in build/dev.
# rules.ps1 reads no program, and CI runs it before anything is built.
find_program(powershell NAMES pwsh powershell REQUIRED)
file(GLOB scripts CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.ps1)
list(REMOVE_ITEM scripts ${CMAKE_SOURCE_DIR}/tests/rules.ps1)
foreach(script IN LISTS scripts)
    cmake_path(GET script STEM name)
    add_test(NAME ${name} COMMAND ${powershell} -NoProfile -File ${script})
endforeach()
