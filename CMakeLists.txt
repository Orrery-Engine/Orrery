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
# Debug information goes into each object (/Z7). With a file per target, sharing a precompiled
# header means copying that file, and the copy waits for every library below to be built, so the
# libraries would compile one after another.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

# Adds the library for one folder under parent. Its headers are reached through an include folder of
# its own, holding a one-line header for each real one, so a file that doesn't link the library
# can't include them. A real header's folder is on nobody's path.
function(addLibrary name parent)
    file(GLOB_RECURSE files CONFIGURE_DEPENDS ${parent}/${name}/*.h ${parent}/${name}/*.cpp)
    add_library(${name} STATIC ${files})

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

foreach(library IN ITEMS core describe world project command hub link sim asset)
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

# Programs include editor/session.h, and the files in editor/ui include session.h by its name. It
# links no renderer, as nothing in it draws yet. The job that puts a viewport in it will link render.
addLibrary(editor ${CMAKE_SOURCE_DIR})
target_include_directories(editor PRIVATE editor)
target_link_libraries(editor PUBLIC core describe world asset)

add_executable(orrery-hub apps/hub/main.cpp)
target_link_libraries(orrery-hub PRIVATE core describe hub project)
target_sources(orrery-hub PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery apps/cli/main.cpp)
target_link_libraries(orrery PRIVATE core describe command hub link project)
target_sources(orrery PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-run apps/runner/main.cpp)
target_link_libraries(orrery-run PRIVATE core describe command hub link project sim render)
target_sources(orrery-run PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-editor apps/editor/main.cpp)
target_link_libraries(orrery-editor PRIVATE editor render)
target_sources(orrery-editor PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

enable_testing()

# doctest's main, compiled once for every program but gpuTests. They all reuse its precompiled
# header too.
add_library(testMain OBJECT tests/unit/main.cpp)
target_link_libraries(testMain PUBLIC doctest::doctest)
target_precompile_headers(testMain PRIVATE tests/pch.h)

file(GLOB_RECURSE testFiles CONFIGURE_DEPENDS tests/*.cpp)
list(FILTER testFiles EXCLUDE REGEX "/tests/gpu/|/tests/unit/main\\.cpp$")

# Adds a department's test program from the files that match the pattern and aren't taken yet. What
# follows the pattern is what the program links.
function(addTests name pattern)
    set(files ${testFiles})
    list(FILTER files INCLUDE REGEX ${pattern})
    list(FILTER testFiles EXCLUDE REGEX ${pattern})
    set(testFiles ${testFiles} PARENT_SCOPE)

    add_executable(${name} ${files})
    target_link_libraries(${name} PRIVATE testMain ${ARGN})
    target_precompile_headers(${name} REUSE_FROM testMain)
    # Every program that opens a project needs this one.
    target_sources(${name} PRIVATE cmake/longPaths.manifest)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

addTests(hubTests "/(unit/(command|hub|workspace|prefab|outside)|together/(server|link|watch))\\.cpp$"
    command hub link httplib::httplib)
addTests(runtimeTests "/unit/(sim|window)\\.cpp$" sim window)
addTests(graphicsTests "/unit/shader\\.cpp$" render)
# tree.cpp opens projects.
addTests(editorTests "/unit/(fields|letters|tree|pick|gizmo)\\.cpp$" editor project asset)
addTests(runnerTests "/together/runner\\.cpp$" hub link sim project httplib::httplib)
# Foundation's takes every file left, so it comes last. platform.cpp includes httplib.h.
addTests(foundationTests "." core describe world project asset httplib::httplib)
# tests/together/runner.cpp starts it.
add_dependencies(runnerTests orrery-run)

# Its cases ask for a card before main, which costs every start seconds, so they have a program.
file(GLOB_RECURSE gpuFiles CONFIGURE_DEPENDS tests/gpu/*.cpp)
add_executable(gpuTests ${gpuFiles})
target_link_libraries(gpuTests PRIVATE render doctest::doctest)
target_precompile_headers(gpuTests REUSE_FROM testMain)

# Each script straight in tests is a test of the built programs, which it finds in build/dev.
# rules.ps1 reads no program, and CI runs it before anything is built.
find_program(powershell NAMES pwsh powershell REQUIRED)
file(GLOB scripts CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.ps1)
list(REMOVE_ITEM scripts ${CMAKE_SOURCE_DIR}/tests/rules.ps1)
foreach(script IN LISTS scripts)
    cmake_path(GET script STEM name)
    add_test(NAME ${name} COMMAND ${powershell} -NoProfile -File ${script})
endforeach()
