// What a test that needs a graphics card asks: whether there is one, and whether anything was said.
// And how it opens a renderer over the tests' own shaders.
#pragma once

#include "core/platform.h"
#include "render/direct3d.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <string>

using orrery::Cache;


// Which of these cards open takes, when each already says whether it traces rays.
inline orrery::Result<size_t> chosen(std::span<const orrery::render::Gpu> cards, bool software) {
    auto known = [&](size_t index) { return cards[index].traces; };
    return orrery::render::direct3d::choose(cards, software, known);
}


// Whether a renderer can open here. Asked once, as doctest calls it for every test before main.
inline bool gpu() {
    using namespace orrery::render;
    static const bool here = chosen(gpus(), false).ok();
    return here;
}


// Whether the debug layer was asked for. Without it nothing is heard of what a close left alive.
inline bool listening() { return orrery::render::direct3d::listening(); }


// Fails the test holding it if Direct3D's debug layer or NVRHI's validation said anything. Declare
// it ahead of every renderer, so that they're closed by the time it looks.
struct Quiet {
    ~Quiet() {
        for (const auto& message : orrery::render::direct3d::said()) {
            FAIL_CHECK(message);
        }
    }
};


// The repository's folder of test shaders.
inline std::filesystem::path testShaders() {
    auto here = std::filesystem::path(__FILE__).parent_path();
    return here / "shaders";
}


// A folder of this run's own under the temporary one, taken away when the run ends.
struct Temporary {
    std::filesystem::path path;

    explicit Temporary(const std::wstring& name) {
        auto process = std::to_wstring(orrery::platform::pid());
        path = std::filesystem::temp_directory_path() / (name + L" " + process);
        std::filesystem::remove_all(path);
    }

    ~Temporary() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};


// Names the folder of shaders in ORRERY_SHADERS while it lasts, or unsets it for an empty path, and
// then puts back what was there.
struct Named {
    std::wstring before;

    explicit Named(const std::filesystem::path& folder) {
        size_t length = 0;
        _wgetenv_s(&length, nullptr, 0, L"ORRERY_SHADERS");

        if (length > 0) {
            before.resize(length);
            _wgetenv_s(&length, before.data(), before.size(), L"ORRERY_SHADERS");
            before.pop_back();
        }

        _wputenv_s(L"ORRERY_SHADERS", folder.c_str());
    }

    ~Named() { _wputenv_s(L"ORRERY_SHADERS", before.c_str()); }
};


// The cache most tests open over, so that the triangle is compiled once for the whole run.
inline Cache& shared() {
    static const Temporary folder(L"orrery gpu cache");
    static Cache cache(folder.path);
    return cache;
}


// Opens a renderer that reads its shaders from a folder, the tests' own unless told otherwise.
inline auto opened(const std::filesystem::path& folder = testShaders(), Cache& cache = shared()) {
    Named named(folder);
    return orrery::render::Renderer::open(cache);
}
