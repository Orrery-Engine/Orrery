// What the scene tree lists for a world.
#include "editor/tree.h"

#include "describe/builtin.h"
#include "editor/letters.h"

#include <algorithm>
#include <map>
#include <ranges>
#include <utility>

namespace orrery::editor {

// The Phosphor icon for what an object is. A light comes first, as a lamp with a shade is still a
// lamp.
static std::string icon(const World& world, Id id) {
    if (world.read<Light>(id)) {
        bool sun = world.get(id, "light", "kind").value() == Json("sun");
        return sun ? "sun" : "lightbulb";
    }

    if (world.read<Camera>(id)) {
        return "video-camera";
    }

    if (world.read<Mesh>(id)) {
        return "cube";
    }

    return "folder-simple";
}


// Gives back the rows the tree lists, top to bottom.
std::vector<Row> rows(const World& world, const std::set<Id>& shut, std::string_view find) {
    std::string wanted = lowered(find);
    bool searching = !wanted.empty();

    // The objects under each parent, as lowered name and ID, which is the order they're listed in.
    // The empty ID holds the ones at the top.
    std::map<Id, std::vector<std::pair<std::string, Id>>> under;
    std::set<Id> kept; // what a search lists

    for (Id id : world.all()) {
        std::string name = lowered(world.name(id));

        if (searching && name.find(wanted) != std::string::npos) {
            // Up to the top, or to where an earlier match has been already.
            Id each = id;
            while (each && kept.insert(each).second) {
                each = world.parent(each);
            }
        }

        under[world.parent(id)].emplace_back(std::move(name), id);
    }

    for (auto& [parent, children] : under) {
        std::ranges::sort(children);
    }

    // A list still to visit rather than recursion, with the next row at the back.
    std::vector<std::pair<Id, int>> waiting; // each object and its depth
    auto wait = [&](Id parent, int depth) {
        auto found = under.find(parent);
        if (found == under.end()) {
            return;
        }

        for (const auto& [name, id] : found->second | std::views::reverse) {
            waiting.emplace_back(id, depth);
        }
    };
    wait(Id{}, 0);

    std::vector<Row> listed;

    while (!waiting.empty()) {
        auto [id, depth] = waiting.back();
        waiting.pop_back();

        if (searching && !kept.contains(id)) {
            continue;
        }

        bool holds = under.contains(id);
        bool closed = holds && !searching && shut.contains(id);
        listed.push_back({id, world.name(id), icon(world, id), depth, holds, closed});

        if (!closed) {
            wait(id, depth + 1);
        }
    }

    return listed;
}

} // namespace orrery::editor

// A line for timing CI. It never merges.
