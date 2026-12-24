#include "hub/undo.h"

#include <set>

namespace orrery {

// An object and everything under it.
static std::set<Id> subtree(const World& world, Id top) {
    std::set<Id> found{top};
    std::vector<Id> visit{top};
    while (!visit.empty()) {
        auto each = visit.back();
        visit.pop_back();
        for (auto child : world.children(each))
            if (found.insert(child).second) visit.push_back(child);
    }
    return found;
}

// The object a command would put something under, or empty.
static Id under(const Command& command) {
    const Json& params = command.params;
    Json parent;
    if (command.method == "object.create") parent = params["parent"];
    if (command.method == "object.set" && params["path"].asText() == "parent") parent = params["value"];
    return parent.isNull() ? Id{} : Id::parse(parent.asText()).value();
}

static Error conflict(const std::string& maker, Id object, const std::string& path, const std::string& what) {
    return {"conflict", path, maker + " " + what + " Ask them to undo that first, or leave yours as it is.", "", object.text()};
}

void Undo::did(const std::string& maker, Entry entry) {
    auto& mine = stacks[maker];
    mine.undo.push_back(std::move(entry));
    mine.redo.clear();
}

const Undo::Entry* Undo::next(const std::string& maker, bool redo) const {
    auto found = stacks.find(maker);
    if (found == stacks.end()) return nullptr;
    const auto& stack = redo ? found->second.redo : found->second.undo;
    return stack.empty() ? nullptr : &stack.back();
}

Result<Ok> Undo::allows(const std::string& maker, const Entry& entry, const World& world) const {
    // What the entry would put something under, and what its deletes would take as the world is now.
    std::set<Id> parents, going;
    for (const auto& command : entry.commands) {
        if (auto parent = under(command)) parents.insert(parent);
        if (command.method == "object.delete") {
            // One that has gone already is left for apply to refuse.
            auto id = Id::parse(command.params["id"].asText()).value();
            if (world.has(id)) going.merge(subtree(world, id));
        }
    }

    for (const auto& [name, theirs] : stacks) {
        if (name == maker) continue;
        // A stack's seqs only go up, so the later entries are all at the top.
        for (auto later = theirs.undo.rbegin(); later != theirs.undo.rend() && later->seq > entry.seq; ++later) {
            for (const auto& touch : later->touched) {
                bool overlaps = going.contains(touch.object);
                for (const auto& mine : entry.touched)
                    overlaps = overlaps || (mine.object == touch.object &&
                                            (mine.path == touch.path || inside(mine.path, touch.path) || inside(touch.path, mine.path)));
                if (overlaps) return conflict(name, touch.object, touch.path, "has written this since.");
                // Made again under the same ID it is another object, and what went back under it could go with its maker.
                if (touch.path.empty() && parents.contains(touch.object))
                    return conflict(name, touch.object, "", "has since made or deleted the object this goes back under.");
            }
            // Their own undo would have nowhere to put it back.
            for (const auto& command : later->commands)
                if (auto parent = under(command); going.contains(parent))
                    return conflict(name, parent, "parent", "needs this object as a parent to undo a later change.");
        }
    }
    return Ok{};
}

void Undo::moved(const std::string& maker, bool redo, Entry made) {
    auto& mine = stacks[maker];
    (redo ? mine.redo : mine.undo).pop_back();
    (redo ? mine.undo : mine.redo).push_back(std::move(made));
}

} // namespace orrery
