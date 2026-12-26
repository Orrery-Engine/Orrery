cmake_minimum_required(VERSION 3.28)
project(imguiCheck LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui
    GIT_TAG b48d1afbe8ee8b238e2961dc363a949dd7304e23 # v1.92.9b-docking
    SYSTEM)
FetchContent_MakeAvailable(imgui)

# Dear ImGui has no CMake file of its own, so its sources are listed here. SYSTEM keeps its headers out of our warnings.
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC d3d11 dxgi d3dcompiler dwmapi)

file(GLOB sources CONFIGURE_DEPENDS source/*.cpp)
add_executable(check ${sources})
target_compile_options(check PRIVATE /W4 /WX /permissive- /utf-8)
target_compile_definitions(check PRIVATE UNICODE NOMINMAX WIN32_LEAN_AND_MEAN ROOM="${CMAKE_CURRENT_SOURCE_DIR}/../../editor/ui/sample/front-room.png")
target_link_libraries(check PRIVATE imgui dwrite d2d1 windowscodecs ole32 shlwapi)
