# The test programs, one for each department, and the labels that say which tests a change reaches.

# The test files compile with no optimising, which is where most of their compile time went. The
# engine keeps /O2. CMake reads these flags once for a whole folder, which is why the tests have a
# CMakeLists.txt of their own. The linker can keep a test file's copy of a function in one of our
# headers, so a time measured in these programs is slower than the engine's. A big scene took the
# hub three times as long to read. Take a budget's figure from orrery bench.
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "/Od /DNDEBUG")
# Beside orrery-run and the shader DLLs, where the scripts and dev.ps1 look for them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# The one main, compiled once for every program. They all reuse its precompiled header too.
add_library(testMain OBJECT unit/main.cpp)
target_link_libraries(testMain PUBLIC doctest::doctest)
target_precompile_headers(testMain PRIVATE pch.h)

file(GLOB_RECURSE testFiles CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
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
    target_sources(${name} PRIVATE ${CMAKE_SOURCE_DIR}/cmake/longPaths.manifest)
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
endfunction()

addTests(runnerTests "/together/runner\\.cpp$" hub link sim project httplib::httplib)
# Its cases ask for a card before main, as gpuTests' do, so runnerTests doesn't hold them.
addTests(captureTests "/together/capture\\.cpp$" command hub link project asset render
    httplib::httplib)
# The rest of together starts hubs and talks to them.
addTests(hubTests "/(unit/(bench|command|hub|presence|title|workspace|prefab|outside)|together/[^/]+)\\.cpp$"
    bench command hub link httplib::httplib)
addTests(runtimeTests "/unit/(sim|window)\\.cpp$" sim window)
addTests(graphicsTests "/unit/shader\\.cpp$" render)
# tree.cpp opens projects.
addTests(editorTests "/unit/(fields|letters|tree|pick|gizmo|drag|orbit|follow)\\.cpp$" editor project asset)
# Foundation's takes every file left, so it comes last. platform.cpp includes httplib.h.
addTests(foundationTests "." core describe world project asset httplib::httplib)
# tests/together/runner.cpp and capture.cpp start orrery-run, and capture.cpp starts orrery too.
add_dependencies(runnerTests orrery-run)
add_dependencies(captureTests orrery-run orrery)

# Its cases ask for a card before main, which costs every start seconds, so they have a program.
file(GLOB_RECURSE gpuFiles CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gpu/*.cpp)
add_executable(gpuTests ${gpuFiles})
# render keeps NVRHI to itself, and these read the headers it uses inside. meshes.cpp sends
# commands, and toolkit.cpp reads scripts with ui.
target_link_libraries(gpuTests PRIVATE testMain render command ui nvrhi)
target_precompile_headers(gpuTests REUSE_FROM testMain)
# toolkit.cpp starts it.
add_dependencies(gpuTests orrery-editor)

# Each script straight in tests is a test of the built programs, which it finds in build/dev.
# rules.ps1 and join.ps1 read no program, and CI runs them before anything is built.
find_program(powershell NAMES pwsh powershell REQUIRED)
file(GLOB scripts CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.ps1)
list(REMOVE_ITEM scripts ${CMAKE_CURRENT_SOURCE_DIR}/rules.ps1
    ${CMAKE_CURRENT_SOURCE_DIR}/join.ps1)
foreach(script IN LISTS scripts)
    cmake_path(GET script STEM name)
    add_test(NAME ${name} COMMAND ${powershell} -NoProfile -File ${script}
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
endforeach()

# ctest runs the tests side by side. gpu has the machine to itself, as the software renderer CI
# draws with takes every processor.
set_tests_properties(gpu PROPERTIES RUN_SERIAL TRUE)
# The two longest start first. Left to the end, one of them would run on with nothing beside it.
# ctest goes by the seconds each test took last time in the same folder, so this is more than any
# of them takes.
set_tests_properties(runnerTests hubTests PROPERTIES COST 1000)


# Each test is labelled with every library of ours it can reach, so that ctest -L hub runs what a
# change in hub could break. A label that's missing is a test skipped with nobody knowing, so they
# come from the links themselves.

get_property(libraries GLOBAL PROPERTY orreryLibraries)
get_property(rootTargets DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY BUILDSYSTEM_TARGETS)
get_property(testTargets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(programs)
foreach(target IN LISTS rootTargets testTargets)
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "EXECUTABLE")
        list(APPEND programs ${target})
    endif()
endforeach()

# Gives back in out every library of ours that a program can reach, through what it links and what
# it's made to wait for, such as orrery-run for the tests that start it.
function(findReach program out)
    set(waiting ${program})
    set(seen)
    set(reached)
    while(waiting)
        list(POP_FRONT waiting each)
        if(each IN_LIST seen OR NOT TARGET ${each})
            continue()
        endif()
        list(APPEND seen ${each})
        if(each IN_LIST libraries)
            list(APPEND reached ${each})
        endif()

        foreach(property IN ITEMS LINK_LIBRARIES MANUALLY_ADDED_DEPENDENCIES)
            get_target_property(next ${each} ${property})
            if(NOT next)
                continue()
            endif()
            # A generator expression would be passed over, and its labels lost.
            if(next MATCHES "\\$<" AND (each IN_LIST libraries OR each IN_LIST programs))
                message(FATAL_ERROR "The test labels can't follow what ${each} links: ${next}")
            endif()
            list(APPEND waiting ${next})
        endforeach()
    endwhile()
    set(${out} ${reached} PARENT_SCOPE)
endfunction()

get_property(tests DIRECTORY PROPERTY TESTS)
foreach(test IN LISTS tests)
    # What the test starts, and so what has to be built for it.
    if(test IN_LIST programs)
        set(starts ${test})
    elseif(test STREQUAL "cli")
        set(starts orrery orrery-hub)
    elseif(test STREQUAL "merge")
        set(starts orrery)
    elseif(test STREQUAL "gpu")
        set(starts gpuTests)
    elseif(test STREQUAL "links")
        # It reads whichever programs are built, and a change's reach builds every one with it.
        set(starts)
    elseif(test STREQUAL "shell")
        # Nothing in the engine can break it, and it enters the developer shell several times, so it
        # has no label. It runs in a full run and by name.
        set(starts)
    else()
        set(starts ${programs})
    endif()

    set(labels)
    foreach(program IN LISTS starts)
        findReach(${program} reached)
        list(APPEND labels ${reached})
    endforeach()
    # links.ps1 reads every program, and a script nobody has described here could read anything.
    if(NOT test IN_LIST programs AND NOT test MATCHES "^(cli|gpu|merge|shell)$")
        set(labels ${libraries})
    endif()
    list(REMOVE_DUPLICATES labels)
    set_tests_properties(${test} PROPERTIES LABELS "${labels}")

    foreach(label IN LISTS labels)
        list(APPEND ${label}Needs ${starts})
    endforeach()
endforeach()

# Building hubReach builds what ctest -L hub needs, and so on for each library. That's what its
# tests start, and every program that has the library in it.
foreach(program IN LISTS programs)
    findReach(${program} reached)
    foreach(library IN LISTS reached)
        list(APPEND ${library}Needs ${program})
    endforeach()
endforeach()
foreach(library IN LISTS libraries)
    add_custom_target(${library}Reach)
    list(REMOVE_DUPLICATES ${library}Needs)
    add_dependencies(${library}Reach ${${library}Needs})
endforeach()
