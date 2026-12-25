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
add_library(engine STATIC ${engineFiles})
target_include_directories(engine PUBLIC engine)
# bcrypt is Windows's own, for the random bytes in windows.cpp.
target_link_libraries(engine PUBLIC flecs::flecs_static yyjson httplib::httplib enkiTS Tracy::TracyClient bcrypt)
target_precompile_headers(engine PRIVATE engine/pch.h)

add_executable(orrery-hub apps/hub/main.cpp)
target_link_libraries(orrery-hub PRIVATE engine)
target_sources(orrery-hub PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery apps/cli/main.cpp)
target_link_libraries(orrery PRIVATE engine)
target_sources(orrery PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

add_executable(orrery-run apps/runner/main.cpp)
target_link_libraries(orrery-run PRIVATE engine)
target_sources(orrery-run PRIVATE cmake/longPaths.manifest cmake/utf8.manifest)

file(GLOB_RECURSE testFiles CONFIGURE_DEPENDS tests/*.cpp)
add_executable(tests ${testFiles})
target_link_libraries(tests PRIVATE engine doctest::doctest)
target_precompile_headers(tests PRIVATE tests/pch.h)
# Every program that opens a project needs this one.
target_sources(tests PRIVATE cmake/longPaths.manifest)
# tests/together/runner.cpp starts it.
add_dependencies(tests orrery-run)

enable_testing()
add_test(NAME unit COMMAND tests)
# The programs as somebody runs them. The script finds them in build/dev.
find_program(powershell NAMES pwsh powershell REQUIRED)
add_test(NAME cli COMMAND ${powershell} -NoProfile -File ${CMAKE_SOURCE_DIR}/tests/cli.ps1)
