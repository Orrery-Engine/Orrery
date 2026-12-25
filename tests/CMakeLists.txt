# The test programs, one for each department, and the labels that say which tests a change reaches.

# The test files compile with no optimising, which is where most of their compile time went. The
# engine keeps /O2. CMake reads these flags once for a whole folder, which is why the tests have a
# CMakeLists.txt of their own.
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "/Od /DNDEBUG")
# Beside orrery-run and the shader DLLs, where the scripts and dev.ps1 look for them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# doctest's main, compiled once for every program but gpuTests. They all reuse its precompiled
# header too.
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
file(GLOB_RECURSE gpuFiles CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gpu/*.cpp)
add_executable(gpuTests ${gpuFiles})
target_link_libraries(gpuTests PRIVATE render doctest::doctest)
target_precompile_headers(gpuTests REUSE_FROM testMain)

# Each script straight in tests is a test of the built programs, which it finds in build/dev.
# rules.ps1 reads no program, and CI runs it before anything is built.
find_program(powershell NAMES pwsh powershell REQUIRED)
file(GLOB scripts CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.ps1)
list(REMOVE_ITEM scripts ${CMAKE_CURRENT_SOURCE_DIR}/rules.ps1)
foreach(script IN LISTS scripts)
    cmake_path(GET script STEM name)
    add_test(NAME ${name} COMMAND ${powershell} -NoProfile -File ${script}
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
endforeach()
