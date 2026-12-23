#pragma once

#include "core/error.h"
#include "core/json.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace orrery {

// The steps that bring a file written by an older Orrery up to date. kind is "object", "scene", "prefab" or "settings".
class Migrations {
public:
    // lift turns a file of version from into the next one. It needn't set v.
    void add(std::string kind, int from, std::function<void(Json&)> lift);
    int latest(std::string_view kind) const; // 1 when nothing is registered
    // Changes the file in memory only. After a refusal it may be half lifted.
    Result<Ok> lift(std::string_view kind, Json& file) const;

private:
    // By kind, then by the version each step starts from. 64 bits, as a file's v can be anything an integer holds.
    std::map<std::string, std::map<int64_t, std::function<void(Json&)>>, std::less<>> steps;
};

} // namespace orrery
