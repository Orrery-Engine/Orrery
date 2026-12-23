# 3.28 is the first with EXCLUDE_FROM_ALL in FetchContent_Declare.
cmake_minimum_required(VERSION 3.28)
project(orrery LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(cmake/deps.cmake)

# Comes after the libraries so that only our own targets get these.
add_compile_options(/W4 /WX /permissive- /utf-8)

file(GLOB_RECURSE engineFiles CONFIGURE_DEPENDS engine/*.h engine/*.cpp)
add_library(engine STATIC ${engineFiles})
target_include_directories(engine PUBLIC engine)
target_link_libraries(engine PUBLIC flecs::flecs_static yyjson httplib::httplib enkiTS Tracy::TracyClient)
target_precompile_headers(engine PRIVATE engine/pch.h)

file(GLOB_RECURSE testFiles CONFIGURE_DEPENDS tests/*.cpp)
add_executable(tests ${testFiles})
target_link_libraries(tests PRIVATE engine doctest::doctest)
# Every program that opens a project needs this one.
target_sources(tests PRIVATE cmake/longPaths.manifest)

enable_testing()
add_test(NAME unit COMMAND tests)
