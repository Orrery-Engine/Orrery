#include "hub/undo.h"

#include <algorithm>
#include <functional>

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
    if (command.method == "object.create" || command.method == "object.move") parent = params["parent"];
    if (command.method == "object.set" && params["path"].asText() == "parent") parent = params["value"];
    return parent.isNull() ? Id{} : Id::parse(parent.asText()).value();
}

// The object a command makes, deletes or moves, which changes what's above it, or empty.
static Id shifts(const Command& command) {
    const Json& params = command.params;
    const bool moving = command.method == "object.move" || (command.method == "object.set" && params["path"].asText() == "parent");
    if (command.method != "object.create" && command.method != "object.delete" && !moving) {
        return {};
    }

    return Id::parse(params["id"].asText()).value();
}


// The way up from an object: itself and each one above it, ending with child if that's on the way.
// moves has the command that put an object where it was, when that isn't where the world has it.
static std::vector<Id> climb(const World& world, const std::map<Id, const Command*>& moves, Id from, Id child) {
    std::vector<Id> way;
    Id above = from;

    // Stepping back can leave two other objects under each other, as an edit from outside has no
    // commands to step back through, so the climb stops where it has been.
    while (above && std::ranges::find(way, above) == way.end()) {
        way.push_back(above);
        if (above == child) {
            break;
        }

        auto moved = moves.find(above);
        if (moved != moves.end()) {
            above = under(*moved->second);
        } else if (world.has(above)) {
            above = world.parent(above);
        } else {
            // It's gone or not made yet, and world.parent can't be asked about it.
            break;
        }
    }

    return way;
}


static Error conflict(const std::string& maker, Id object, const std::string& path, const std::string& what) {
    return {"conflict", path, maker + " " + what + " Ask them to undo that first, or leave yours as it is.", "", object.text()};
}

void Undo::did(const std::string& maker, Entry entry) {
    auto& mine = stacks[maker];
    mine.undo.push_back(std::move(entry));
    mine.redo.clear();
}

bool Undo::joins(const std::string& maker, const std::string& step, Id scene, const World& world) const {
    const Entry* newest = next(maker, false);
    if (step.empty() || !newest || newest->step != step || newest->scene != scene) {
        return false;
    }

    // Joining takes the entry past what others have written since it was last added to, and an undo
    // only looks at what came after. So it has to be one that could still be undone now.
    const auto allowed = allows(maker, *newest, world);
    return allowed.ok() && !allowed.value();
}


// Whether what an entry already runs leaves a value as this command would have, so that it needn't
// be kept.
static bool covered(const std::vector<Command>& kept, const Command& command) {
    if (command.method != "object.set") {
        return false;
    }

    auto same = [&](const Command& each) {
        return each.method == "object.set" && each.params["id"] == command.params["id"] && each.params["path"] == command.params["path"];
    };

    // Objects move in the order the commands run, and another order can close a loop. So a parent is
    // only left out when the older one is the very next to run.
    if (command.params["path"].asText() == "parent") {
        return !kept.empty() && same(kept.front());
    }

    return std::ranges::any_of(kept, same);
}


void Undo::join(const std::string& maker, Entry made) {
    // Nothing to redo can be left, as an undo clears the step that joining asks for.
    Entry& entry = stacks[maker].undo.back();

    auto written = [&](Id object, const std::string& path) {
        return std::ranges::any_of(entry.touched, [&](const Touch& touch) { return touch.object == object && touch.path == path; });
    };

    // A value the entry had written already goes back to whoever had it before the step. The new
    // ones go in front, so that where two paths overlap the older is given back last.
    std::erase_if(made.held, [&](const Held& held) { return written(held.object, held.path); });
    entry.held.insert(entry.held.begin(), made.held.begin(), made.held.end());

    for (const auto& touch : made.touched) {
        if (!written(touch.object, touch.path)) {
            entry.touched.push_back(touch);
        }
    }

    // They run ahead of what's there. Taken last first, they keep their own order.
    for (auto command = made.commands.rbegin(); command != made.commands.rend(); ++command) {
        if (!covered(entry.commands, *command)) {
            entry.commands.insert(entry.commands.begin(), std::move(*command));
        }
    }

    entry.about.insert(made.about.begin(), made.about.end());
    entry.seq = made.seq;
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
    // Everything it would put under a parent, each with the way up from that parent.
    struct Put {
        Id child;
        std::vector<Id> way;
    };
    std::vector<Put> puts;
    // The command that last put each object where it is, as far as the reversal has got.
    std::map<Id, const Command*> moves;
    for (const auto& command : entry.commands) {
        const Id shifted = shifts(command);
        // Only where an object ends up matters to the others' later undos.
        std::erase_if(puts, [&](const Put& put) { return put.child == shifted; });

        // Climbed as things stand when this command's turn comes, as apply would refuse a loop then
        // even if a later command opened it again.
        if (auto parent = under(command)) {
            parents.emplace(parent, shifted);
            auto way = climb(world, moves, parent, shifted);
            if (way.back() == shifted) {
                for (auto each : way) {
                    links.emplace(each, shifted);
                }
            }
            puts.push_back({shifted, std::move(way)});
        }
        if (shifted) {
            moves[shifted] = &command;
        }

        if (command.method == "object.delete") {
            // One that has gone already is left for apply to refuse.
            auto id = Id::parse(command.params["id"].asText()).value();
            if (!world.has(id)) continue;
            for (auto each : subtree(world, id)) {
                // What an earlier command here moves out from under it stays.
                if (climb(world, moves, each, id).back() == id) {
                    going.emplace(each, id);
                }
            }
        }
    }

    Id skipping; // the maker's object an edit from outside is in the way of. Another maker's conflict wins over it.
    // The others' later entries, each with its maker. None are kept for an undo that puts nothing
    // under a parent.
    std::vector<std::pair<const Entry*, const std::string*>> since;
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
                    what = "has since moved something this goes back under, and the two would hold each other.";
                }
                if (!own) continue;
                if (name != outsideMaker) return conflict(name, touch.object, touch.path, what);
                skipping = own;
            }
            if (!puts.empty()) {
                since.emplace_back(&*later, &name);
            }

            // Their own undo would have nowhere to put it back.
            if (going.empty()) continue;
            for (const auto& command : later->commands)
                if (auto parent = under(command); going.contains(parent))
                    return conflict(name, parent, "parent", "needs this object as a parent to undo a later change.");
        }
    }

    // A skipped undo puts nothing anywhere.
    if (skipping || puts.empty()) {
        return skipping;
    }

    // The others can still undo back to each moment since, so none of those may close a loop. The
    // newest comes first, whoever made it.
    std::ranges::sort(since, std::greater<>{}, [](const auto& each) { return each.first->seq; });

    // moves goes on to hold the command that put each object where it was at that moment. A long
    // session has thousands, and reading the parent out of every one would take most of the time here.
    for (const auto& [later, name] : since) {
        // One command at a time, as their undo runs them, and a state between two can be the one
        // that loops.
        for (const auto& command : later->commands) {
            // A delete counts, as an object that's gone is under nothing.
            const Id id = shifts(command);
            if (!id) {
                continue;
            }
            moves[id] = &command;

            for (auto& [child, way] : puts) {
                // Only a move of something on the way up changes it. Climbing again for every other
                // move would hold the lock for tens of ms after a few thousand of them.
                if (std::ranges::find(way, id) == way.end()) {
                    continue;
                }

                way = climb(world, moves, way.front(), child);
                if (way.back() == child) {
                    return conflict(*name, id, "parent", "can still undo a move that this would turn into a loop.");
                }
            }
        }
    }

    return Id{};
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

    // A drag that has been undone is over, and nothing joins what was under it.
    if (!from.empty()) {
        from.back().step.clear();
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

    // A drag that has been undone is over, and nothing joins what was under it.
    if (!mine.undo.empty()) {
        mine.undo.back().step.clear();
    }
}

} // namespace orrery
