# The libraries the engine builds on. Each is pinned to the commit of a release tag, or to the
# SHA256 of a release's download. NVRHI tags no releases, so it has a commit alone.
include(FetchContent)

# Seconds one worktree waits while another fetches, long enough for all of them on a busy laptop.
set(lockWait 3600)

# The sources are fetched once for the whole clone, into the main worktree's build/shared, and each
# worktree compiles its own copy under its own build/dev/_deps. CI caches the sources in
# build/dev/_deps, and a copy without Git has nobody to share with, so both keep theirs there.
set(compiled ${CMAKE_BINARY_DIR}/_deps)
if(NOT DEFINED ENV{CI} AND EXISTS ${CMAKE_SOURCE_DIR}/.git)
    find_package(Git REQUIRED)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --path-format=absolute --git-common-dir
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE gitDir
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY)
    cmake_path(GET gitDir PARENT_PATH clone)

    # Named after the repositories, commits, addresses and hashes declared below, so a branch with
    # other pins can't change the sources under a build. Nothing else in this file counts, comments
    # included, as a new name costs a quarter of an hour of fetching.
    file(READ ${CMAKE_CURRENT_LIST_FILE} pins)
    string(REGEX REPLACE "#[^\n]*" "" pins "${pins}")
    string(REGEX MATCHALL "(GIT_REPOSITORY|GIT_TAG|URL|URL_HASH) +[^ \r\n]+" pins "${pins}")
    string(SHA256 pins "${pins}")
    string(SUBSTRING ${pins} 0 12 pins)

    # Not a cache variable, so it wins over the one an older build folder has saved.
    set(FETCHCONTENT_BASE_DIR ${clone}/build/shared/${pins})

    # Says every source is in this folder. It's only believed here, where the folder's name changes
    # with the pins. build/dev/_deps keeps its name, so one there would leave old sources in place.
    set(ready ${FETCHCONTENT_BASE_DIR}/ready)
endif()

# Cache variables, because flecs asks for CMake 3.10, where option() throws a plain variable away.
set(FLECS_SHARED OFF CACHE BOOL "")
set(ENKITS_BUILD_C_INTERFACE OFF CACHE BOOL "")
set(ENKITS_BUILD_EXAMPLES OFF CACHE BOOL "")
# cpp-httplib links whichever of these it finds, so the build would differ between machines.
# The hub listens on 127.0.0.1 only and needs neither TLS nor compression.
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "")
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "")
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "")
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "")
# How many lists and maps may sit inside each other. Turning them into our own values recurses once a level, so a file of
# nothing but [ would run out of stack and take the hub down. A plain variable, because a build folder made earlier has
# this cached as OFF and a cache default wouldn't replace it.
set(YYJSON_READER_DEPTH_LIMIT 64)
# simdutf builds its tests and its tools unless it's told not to.
set(SIMDUTF_TESTS OFF CACHE BOOL "")
set(SIMDUTF_TOOLS OFF CACHE BOOL "")
# We draw with Direct3D 12 only.
set(NVRHI_WITH_VULKAN OFF CACHE BOOL "")
# NVRHI would fetch a DirectX-Headers of its own choosing. It uses ours, declared ahead of it.
set(NVRHI_FETCH_DIRECTX_HEADERS OFF CACHE BOOL "")
set(NVRHI_INSTALL OFF CACHE BOOL "")
# Linked into our programs. A runner with no window would still load an SDL3.dll every time.
set(SDL_SHARED OFF CACHE BOOL "")
set(SDL_STATIC ON CACHE BOOL "")
set(SDL_TEST_LIBRARY OFF CACHE BOOL "")
# fastgltf would download a simdjson and a simdutf itself. Off, it can only use the two below.
set(FASTGLTF_DOWNLOAD_SIMDJSON OFF CACHE BOOL "")
set(FASTGLTF_DOWNLOAD_SIMDUTF OFF CACHE BOOL "")
set(FASTGLTF_ENABLE_INSTALL OFF CACHE BOOL "")

# SYSTEM keeps their headers out of our warnings. EXCLUDE_FROM_ALL builds only what we link.
FetchContent_Declare(flecs
    GIT_REPOSITORY https://github.com/SanderMertens/flecs
    GIT_TAG 6566d4b7bdc597d0b74d5e0a4104d4ae6ac49402 # v4.2.0
    BINARY_DIR ${compiled}/flecs-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(yyjson
    GIT_REPOSITORY https://github.com/ibireme/yyjson
    GIT_TAG 6447536015f3d600f3d65323b10976103b337ca7 # 0.13.0
    BINARY_DIR ${compiled}/yyjson-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib
    GIT_TAG 573302761d94ac186b892938e112fec4e337f6da # v0.72.0
    BINARY_DIR ${compiled}/httplib-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(enkits
    GIT_REPOSITORY https://github.com/dougbinks/enkiTS
    GIT_TAG 0289cf6ffce86697e1f46cb4eeca1c946bffec71 # v1.12
    BINARY_DIR ${compiled}/enkits-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest
    GIT_TAG 2d0a9359a60c51affe2a9bebb1be1dca47868151 # v2.5.3
    BINARY_DIR ${compiled}/doctest-build
    SYSTEM EXCLUDE_FROM_ALL)
# TRACY_ENABLE is off unless a build asks for it with -DTRACY_ENABLE=ON.
FetchContent_Declare(tracy
    GIT_REPOSITORY https://github.com/wolfpld/tracy
    GIT_TAG 460c346d4ffae20469ce628e102ba13aace947e7 # v0.15.1
    BINARY_DIR ${compiled}/tracy-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(directxheaders
    GIT_REPOSITORY https://github.com/microsoft/DirectX-Headers
    GIT_TAG 6064ae312901a77e8700e84a2341470d050fcbca # v1.721.2
    BINARY_DIR ${compiled}/directxheaders-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(nvrhi
    GIT_REPOSITORY https://github.com/NVIDIA-RTX/NVRHI
    GIT_TAG 648f745142a929a1a61c91799a3be1f6969bbcf8
    BINARY_DIR ${compiled}/nvrhi-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(sdl
    GIT_REPOSITORY https://github.com/libsdl-org/SDL
    GIT_TAG 4efb4a0d95e8187a77f2574d197e6843e483c5bf # release-3.4.22
    BINARY_DIR ${compiled}/sdl-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(simdjson
    GIT_REPOSITORY https://github.com/simdjson/simdjson
    GIT_TAG a4d43ea3620344f64e058a896ed9c9237f57d924 # v5.5.0
    BINARY_DIR ${compiled}/simdjson-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(simdutf
    GIT_REPOSITORY https://github.com/simdutf/simdutf
    GIT_TAG 63c6779587cefaf043442fb248c594b71557336c # v9.6.0
    BINARY_DIR ${compiled}/simdutf-build
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(fastgltf
    GIT_REPOSITORY https://github.com/spnda/fastgltf
    GIT_TAG 9a4233aec7d4f275fe7d56c5ed91c57ff605a007 # v1.0.3
    BINARY_DIR ${compiled}/fastgltf-build
    SYSTEM EXCLUDE_FROM_ALL)
# The two shader compilers come already built, so they're only unpacked.
FetchContent_Declare(slang
    URL https://github.com/shader-slang/slang/releases/download/v2026.24.2/slang-2026.24.2-windows-x86_64.zip
    URL_HASH SHA256=fb138ece3d9d67ecd34006a19cd08e60e089e3bbe2fab6949f6ae7f09bada757 # v2026.24.2
    BINARY_DIR ${compiled}/slang-build)
FetchContent_Declare(dxc
    URL https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.10.2611/dxc_2026_11_26.zip
    URL_HASH SHA256=c3a3a2ae487b80907671eb2b141749a875fe316f50de228d1bf20eb96374f113 # v1.10.2611
    BINARY_DIR ${compiled}/dxc-build)

message(STATUS "Libraries come from ${FETCHCONTENT_BASE_DIR}.")

# Two worktrees can configure at the same moment, and only one may write the shared sources.
if(DEFINED ready AND NOT EXISTS ${ready})
    message(STATUS "They may not all be there yet. "
        "If another worktree is fetching them, this waits for it.")
    file(LOCK ${FETCHCONTENT_BASE_DIR}/lock TIMEOUT ${lockWait} RESULT_VARIABLE locked)
    if(NOT locked STREQUAL "0")
        message(FATAL_ERROR
            "Gave up after ${lockWait} seconds waiting for another configure to fetch libraries "
            "into ${FETCHCONTENT_BASE_DIR}. Run this again when it has finished. "
            "CMake said: ${locked}")
    endif()
endif()

# Looked for after the wait too, since whoever held the lock has probably just fetched everything.
if(DEFINED ready AND EXISTS ${ready})
    # CMake then takes the sources as they lie and writes nothing to the shared folder, so there is
    # nothing to take turns over. A plain variable, so no build folder saves it past a new pin.
    set(FETCHCONTENT_FULLY_DISCONNECTED ON)
    file(LOCK ${FETCHCONTENT_BASE_DIR}/lock RELEASE)
endif()

# CI puts sccache here, in .github/actions/libraries, and compiles the libraries through it. No
# laptop does. sccache can't keep a file that uses a precompiled header or writes its debug
# information to a shared .pdb. CMake reads these as each target is made, so the libraries get them
# and our own targets, made after they're unset, don't.
set(sccache ${CMAKE_SOURCE_DIR}/build/sccache/sccache.exe)
if(DEFINED ENV{CI} AND EXISTS ${sccache})
    set(CMAKE_C_COMPILER_LAUNCHER ${sccache})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${sccache})
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded)
    set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
endif()

# The order matters. NVRHI looks for the DirectX-Headers targets, and fastgltf for simdjson's and
# simdutf's, at the moment each is configured.
FetchContent_MakeAvailable(flecs yyjson httplib enkits doctest tracy
    directxheaders nvrhi sdl simdjson simdutf fastgltf slang dxc)

if(DEFINED ENV{CI} AND EXISTS ${sccache})
    unset(CMAKE_C_COMPILER_LAUNCHER)
    unset(CMAKE_CXX_COMPILER_LAUNCHER)
    unset(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT)
    unset(CMAKE_DISABLE_PRECOMPILE_HEADERS)
endif()

if(DEFINED ready AND NOT FETCHCONTENT_FULLY_DISCONNECTED)
    file(TOUCH ${ready})
    file(LOCK ${FETCHCONTENT_BASE_DIR}/lock RELEASE)
endif()

# The shader compilers have no build of their own, so they're described here. Slang's own
# slangConfig.cmake isn't used: it saves where it found slangc in the cache, and a later pin would
# go on running the old one.
add_library(slang SHARED IMPORTED)
set_target_properties(slang PROPERTIES
    IMPORTED_LOCATION ${slang_SOURCE_DIR}/bin/slang.dll
    IMPORTED_IMPLIB ${slang_SOURCE_DIR}/lib/slang.lib
    INTERFACE_INCLUDE_DIRECTORIES ${slang_SOURCE_DIR}/include)

# Only its headers. Slang loads dxcompiler.dll itself.
add_library(dxc INTERFACE IMPORTED)
set_target_properties(dxc PROPERTIES INTERFACE_INCLUDE_DIRECTORIES ${dxc_SOURCE_DIR}/inc)
