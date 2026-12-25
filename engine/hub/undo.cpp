#include "hub/undo.h"

#include <algorithm>

namespace orrery {

std::set<Id> subtree(const World& world, Id top) {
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

// The objects that would be in a loop if child went under parent: parent and each one above it, as
// far as child. None when parent isn't child's descendant.
static std::vector<Id> loop(const World& world, Id parent, Id child) {
    std::vector<Id> links;
    Id above = parent;

    // The parent may be gone or not made yet, and world.parent can't be asked about it.
    while (above && above != child && world.has(above)) {
        links.push_back(above);
        above = world.parent(above);
    }

    if (above != child) {
        links.clear();
    }

    return links;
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

Result<Id> Undo::allows(const std::string& maker, const Entry& entry, const World& world) const {
    // What the entry would put something under, the links of any loop that would close, and what its
    // deletes would take as the world is now, each with the maker's own object it concerns.
    std::map<Id, Id> parents, links, going;
    for (const auto& command : entry.commands) {
        if (auto parent = under(command)) {
            const auto child = Id::parse(command.params["id"].asText()).value();
            parents.emplace(parent, child);
            for (auto each : loop(world, parent, child)) {
                links.emplace(each, child);
            }
        }
        if (command.method == "object.delete") {
            // One that has gone already is left for apply to refuse.
            auto id = Id::parse(command.params["id"].asText()).value();
            if (!world.has(id)) continue;
            for (auto each : subtree(world, id)) going.emplace(each, id);
        }
    }

    Id skipping; // the maker's object an edit from outside is in the way of. Another maker's conflict wins over it.
    for (const auto& [name, theirs] : stacks) {
        if (name == maker) continue;
        // A stack's seqs only go up, so the later entries are all at the top.
        for (auto later = theirs.undo.rbegin(); later != theirs.undo.rend() && later->seq > entry.seq; ++later) {
            for (const auto& touch : later->touched) {
                Id own; // the maker's object this write is in the way of
                const char* what = "has written this since.";
                for (const auto& mine : entry.touched)
                    if (mine.object == touch.object &&
                        (mine.path == touch.path || inside(mine.path, touch.path) || inside(touch.path, mine.path)))
                        own = mine.object;
                if (!own && going.contains(touch.object)) own = going.at(touch.object);
                // Made again under the same ID it is another object, and what went back under it could go with its maker.
                if (!own && touch.path.empty() && parents.contains(touch.object)) {
                    own = parents.at(touch.object);
                    what = "has since made or deleted the object this goes back under.";
                }
                // A link was moved, or made again, which puts it somewhere too.
                if (!own && links.contains(touch.object) && (touch.path == "parent" || touch.path.empty())) {
                    own = links.at(touch.object);
                    what = "has since moved the object this goes back under, and the two would hold each other.";
                }
                if (!own) continue;
                if (name != outsideMaker) return conflict(name, touch.object, touch.path, what);
                skipping = own;
            }
            // Their own undo would have nowhere to put it back.
            for (const auto& command : later->commands)
                if (auto parent = under(command); going.contains(parent))
                    return conflict(name, parent, "parent", "needs this object as a parent to undo a later change.");
        }
    }
    return skipping;
}


// Takes off the next entry, which an edit from outside is in the way of. An undo entry's writes
// still stand, so it goes to outside, who never undoes, and goes on stopping whoever wrote before
// it.
void Undo::skip(const std::string& maker, bool redo) {
    auto& mine = stacks[maker];
    auto& from = redo ? mine.redo : mine.undo;

    Entry entry = std::move(from.back());
    from.pop_back();

    if (redo) {
        return;
    }

    // Nothing will run them, and allows would read them as parents that somebody's undo still needs.
    entry.commands.clear();

    // In its place by seq, as allows stops reading a stack at the first entry that's older.
    auto& kept = stacks[outsideMaker].undo;
    auto place = std::ranges::upper_bound(kept, entry.seq, {}, &Entry::seq);
    kept.insert(place, std::move(entry));
}


void Undo::moved(const std::string& maker, bool redo, Entry made) {
    auto& mine = stacks[maker];
    (redo ? mine.redo : mine.undo).pop_back();
    (redo ? mine.undo : mine.redo).push_back(std::move(made));
}

} // namespace orrery
