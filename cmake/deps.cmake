# The libraries the engine builds on. Each is pinned to the commit of a release tag.
include(FetchContent)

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

# SYSTEM keeps their headers out of our warnings. EXCLUDE_FROM_ALL builds only what we link.
FetchContent_Declare(flecs
    GIT_REPOSITORY https://github.com/SanderMertens/flecs
    GIT_TAG 6566d4b7bdc597d0b74d5e0a4104d4ae6ac49402 # v4.2.0
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(yyjson
    GIT_REPOSITORY https://github.com/ibireme/yyjson
    GIT_TAG 6447536015f3d600f3d65323b10976103b337ca7 # 0.13.0
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib
    GIT_TAG 573302761d94ac186b892938e112fec4e337f6da # v0.72.0
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(enkits
    GIT_REPOSITORY https://github.com/dougbinks/enkiTS
    GIT_TAG 0289cf6ffce86697e1f46cb4eeca1c946bffec71 # v1.12
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest
    GIT_TAG 2d0a9359a60c51affe2a9bebb1be1dca47868151 # v2.5.3
    SYSTEM EXCLUDE_FROM_ALL)
# TRACY_ENABLE is off unless a build asks for it with -DTRACY_ENABLE=ON.
FetchContent_Declare(tracy
    GIT_REPOSITORY https://github.com/wolfpld/tracy
    GIT_TAG 460c346d4ffae20469ce628e102ba13aace947e7 # v0.15.1
    SYSTEM EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(flecs yyjson httplib enkits doctest tracy)
