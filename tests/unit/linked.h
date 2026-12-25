// Links and junctions that a test puts on disk.
#pragma once

#include "core/platform.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

inline bool mklink(const std::wstring& kind, std::filesystem::path at, std::filesystem::path target) {
    auto command =
        L"mklink " + kind + L" \"" + at.make_preferred().native() + L"\" \"" + target.make_preferred().native() + L"\" >nul 2>&1";
    return _wsystem(command.c_str()) == 0;
}


// A link, taken away again when this goes, so that cleaning the folder up can't follow it, even
// after a check has failed partway. The kind is mklink's: /J junction, /H hard link, none for a
// file link.
struct Linked {
    std::filesystem::path link;

    Linked(const std::wstring& kind, const std::filesystem::path& at, const std::filesystem::path& target) : link(at) {
        REQUIRE(mklink(kind, at, target));
    }
    ~Linked() {
        std::error_code ignored;
        std::filesystem::remove(link, ignored);
    }
};


// False where Windows won't make a file link, tried in this folder. CI's machine has the right, so
// there it fails.
inline bool fileLinks(const std::filesystem::path& folder) {
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "probe") << "probe";
    if (mklink(L"", folder / "probed", folder / "probe")) {
        std::filesystem::remove(folder / "probed");
        return true;
    }

    size_t length = 0;
    getenv_s(&length, nullptr, 0, "CI");
    REQUIRE(length == 0);
    MESSAGE("Windows refused a file link here, so this case didn't run.");
    return false;
}
