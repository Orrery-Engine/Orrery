#include "project/migrate.h"

#include <exception>
#include <stdexcept>
#include <utility>

namespace orrery {

void Migrations::add(std::string kind, int from, std::function<void(Json&)> lift) {
    if (!steps[kind].emplace(from, std::move(lift)).second)
        throw std::logic_error("There is already a step from version " + std::to_string(from) + " of " + kind + " files.");
}

int Migrations::latest(std::string_view kind) const {
    auto found = steps.find(kind);
    return found == steps.end() ? 1 : static_cast<int>(found->second.rbegin()->first + 1);
}

Result<Ok> Migrations::lift(std::string_view kind, Json& file) const {
    if (!file.isMap()) return Error{"mismatch", "", "A file has to hold a map, inside { and }.", "a map", ""};
    if (!file.has("v")) return Error{"invalid", "v", "The file has no v, its version number. Add it.", "", ""};
    // Asked through a const view, which adds nothing to the file.
    const Json& given = std::as_const(file)["v"];
    if (!given.isInt()) return Error{"mismatch", "v", "A version is a whole number.", "an integer with no decimal point", ""};

    auto version = given.asInt();
    auto newest = latest(kind);
    if (version > newest)
        return Error{"invalid", "v", "A newer Orrery wrote this file. Update Orrery to open it.", "at most " + std::to_string(newest),
                     std::to_string(version)};

    auto found = steps.find(kind);
    while (version < newest) {
        if (found == steps.end() || !found->second.contains(version))
            return Error{"invalid", "v", "Orrery can't bring a file of this version up to date. Check its v.", "", std::to_string(version)};
        try {
            found->second.at(version)(file);
            file["v"] = ++version;
        } catch (const std::exception&) {
            // Usually Json, refusing to write into a value of a kind the step didn't expect.
            return Error{"invalid", "v", "The file couldn't be brought up to date. Something in it isn't what its version should hold.", "",
                         std::to_string(version)};
        }
    }
    return Ok{};
}

} // namespace orrery
