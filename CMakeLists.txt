# 3.28 is the first with EXCLUDE_FROM_ALL in FetchContent_Declare.
cmake_minimum_required(VERSION 3.28)
project(orrery LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# We have no C++ modules, and CMake would otherwise read every file once to look for them. Set above
# the libraries so that theirs aren't read either.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

include(cmake/libraries.cmake)

# Comes after the libraries so that only our own targets get these.
add_compile_options(/W4 /WX /permissive- /utf-8)
# CMake links with /INCREMENTAL in this build type, and a tests.exe once kept old engine code through a relink. A passing
# run on old code is the worst a build can do. The cause was never proved, and incremental linking is the likeliest.
add_link_options(/INCREMENTAL:NO)
# Debug information goes into each object (/Z7). With a file per target, sharing a precompiled
# header means copying that file, and the copy waits for every library below to be built, so the
# libraries would compile one after another.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

# Adds the library for one folder under parent. Its headers are reached through an include folder of
# its own, holding a one-line header for each real one, so a file that doesn't link the library
# can't include them. A real header's folder is on nobody's path. What follows parent names the
# folders inside this one that are libraries of their own.
function(addLibrary name parent)
    file(GLOB_RECURSE files CONFIGURE_DEPENDS ${parent}/${name}/*.h ${parent}/${name}/*.cpp)
    foreach(inner IN LISTS ARGN)
        file(GLOB_RECURSE theirs CONFIGURE_DEPENDS
            ${parent}/${name}/${inner}/*.h ${parent}/${name}/${inner}/*.cpp)
        list(REMOVE_ITEM files ${theirs})
    endforeach()
    add_library(${name} STATIC ${files})
    set_property(GLOBAL APPEND PROPERTY orreryLibraries ${name})

    set(folder ${CMAKE_BINARY_DIR}/include/${name})
    list(FILTER files INCLUDE REGEX "\\.h$")
    foreach(header IN LISTS files)
        cmake_path(RELATIVE_PATH header BASE_DIRECTORY ${parent} OUTPUT_VARIABLE spelled)
        # Written only when it changes, so configuring again compiles nothing.
        file(CONFIGURE OUTPUT ${folder}/${spelled} CONTENT "#include \"@header@\"\n" @ONLY)
    endforeach()
    target_include_directories(${name} PUBLIC ${folder})
endfunction()

# Each engine library links the ones $allowed in .github/scripts/rules.ps1 lets it include. Ours are
# PUBLIC, as their headers include each other's. A library from outside is PRIVATE when only a .cpp
# includes it.
set(engine ${CMAKE_SOURCE_DIR}/engine)

# The engine's precompiled header is compiled once, here. A target of its own, as core's libraries
# bring definitions that the others don't have, and MSVC then refuses to share it. The source is
# an empty file, written because a target needs one.
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/enginePch.cpp CONTENT "")
add_library(enginePch OBJECT ${CMAKE_BINARY_DIR}/enginePch.cpp)
# For Tracy's definitions, which every engine file has when a build asks for profiling.
target_link_libraries(enginePch PRIVATE Tracy::TracyClient)
target_precompile_headers(enginePch PRIVATE engine/pch.h)

addLibrary(core ${engine})
# Tracy is PUBLIC, as any folder may be profiled. bcrypt is Windows's own, for the random bytes in
# windows.cpp.
target_link_libraries(core PUBLIC Tracy::TracyClient PRIVATE yyjson enkiTS bcrypt)

addLibrary(describe ${engine})
target_link_libraries(describe PUBLIC core)

addLibrary(world ${engine})
target_link_libraries(world PUBLIC core describe PRIVATE flecs::flecs_static)

addLibrary(project ${engine})
target_link_libraries(project PUBLIC core describe world)

addLibrary(command ${engine})
target_link_libraries(command PUBLIC core describe world project)

addLibrary(hub ${engine})
target_link_libraries(hub PUBLIC core describe world project command PRIVATE httplib::httplib)

addLibrary(link ${engine})
target_link_libraries(link PUBLIC core command PRIVATE httplib::httplib)

addLibrary(sim ${engine})
target_link_libraries(sim PUBLIC core describe world command)

addLibrary(asset ${engine})
target_link_libraries(asset PUBLIC core project PRIVATE fastgltf::fastgltf simdjson::simdjson)

# Graphics is in window and render, which the hub and the command line don't link.
addLibrary(window ${engine})
target_link_libraries(window PUBLIC core PRIVATE SDL3::SDL3)

addLibrary(render ${engine})
# delayimp is what /DELAYLOAD needs to load a DLL at its first call.
target_link_libraries(render PUBLIC core describe world asset window
    PRIVATE nvrhi nvrhi_d3d12 slang dxc delayimp dxgi.lib dxguid.lib)

# Outside engine, as only orrery runs it. It's a library so that a test can reach its arithmetic.
addLibrary(bench ${CMAKE_SOURCE_DIR})
target_link_libraries(bench PUBLIC core project hub link)

foreach(library IN ITEMS core describe world project command hub link sim asset bench)
    target_precompile_headers(${library} REUSE_FROM enginePch)
endforeach()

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

# The editor's rules. Programs include editor/session.h, and the files in editor/panels will include
# session.h by its name. It links no renderer, as nothing in it draws.
addLibrary(editor ${CMAKE_SOURCE_DIR} ui)
target_include_directories(editor PRIVATE editor)
target_link_libraries(editor PUBLIC core describe world asset)

# What the editor draws with. The last three are Windows' own: dwrite for the letters, d2d1 for the
# icons, and shlwapi to hand it an icon that's in memory.
addLibrary(ui ${CMAKE_SOURCE_DIR}/editor)
target_link_libraries(ui PUBLIC core window render imgui PRIVATE nvrhi dwrite d2d1 shlwapi)

# The picture behind the sample's glass, copied beside the programs as the shaders are.
set(roomCopy ${CMAKE_BINARY_DIR}/front-room.png)
add_custom_command(OUTPUT ${roomCopy}
    COMMAND ${CMAKE_COMMAND} -E copy
        ${CMAKE_SOURCE_DIR}/editor/ui/sample/front-room.png ${roomCopy}
    DEPENDS ${CMAKE_SOURCE_DIR}/editor/ui/sample/front-room.png)
add_custom_target(samplePicture DEPENDS ${roomCopy})
add_dependencies(ui samplePicture)

add_executable(orrery-hub apps/hub/main.cpp)
target_link_libraries(orrery-hub PRIVATE core describe hub project)
target_sources(orrery-hub PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery apps/cli/main.cpp apps/cli/capture.cpp)
target_link_libraries(orrery PRIVATE bench core describe command hub link project)
target_sources(orrery PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-run apps/runner/main.cpp apps/runner/game.cpp apps/runner/follow.cpp
    apps/runner/capture.cpp apps/runner/card.cpp apps/runner/reload.cpp)
target_link_libraries(orrery-run PRIVATE core describe command hub link project sim asset render)
target_sources(orrery-run PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-editor apps/editor/main.cpp)
# It doesn't link editor until something in it uses the rules. gpuTests starts this program, so from
# then on a change to a rule runs the graphics tests as well.
target_link_libraries(orrery-editor PRIVATE core asset project render window ui)
target_sources(orrery-editor PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

enable_testing()
add_subdirectory(tests)
