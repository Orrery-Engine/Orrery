#pragma once

#include "command/command.h"
#include "command/title.h"
#include "core/error.h"
#include "core/id.h"
#include "hub/notices.h"
#include "world/world.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace orrery {

// The maker under which edits made to the files are applied. The hub refuses a command that claims it.
inline const std::string outsideMaker = "outside";

// An object and everything under it.
std::set<Id> subtree(const World& world, Id top);

// Each maker's stacks of what can be reversed. Nothing here locks, so the caller has to.
class Undo {
public:
    // One command, undo or redo that went in, and what it takes to reverse it.
    struct Entry {
        Id scene;
        uint64_t seq = 0;              // the last one it took
        std::vector<Command> commands; // what reverses it, in the order to apply
        std::vector<Touch> touched;    // what it wrote
        std::vector<Held> held;        // who had written that before, to give it back to
        Wording wording;               // of the command that made it, kept through undo and redo
        std::set<Id> about;            // the objects its commands were about, kept the same way
        std::string step;              // what a command has to name to join it, empty when none can
    };

    void did(const std::string& maker, Entry entry); // a new command, which ends what the maker could redo
    // Whether a command under step may join the maker's newest undo entry. world is scene's, as it is
    // before the command goes in.
    bool joins(const std::string& maker, const std::string& step, Id scene, const World& world) const;
    // As did, for a command that joins: made goes into the maker's newest entry. Ask joins first.
    void join(const std::string& maker, Entry made);
    // The maker's next undo, or redo, and null when there's none.
    const Entry* next(const std::string& maker, bool redo) const;
    // A conflict if another maker's later work is in the way of reversing entry. When only an edit from outside is in
    // the way, gives the maker's own object that it's in the way of, and otherwise no ID. world is the entry's scene.
    Result<Id> allows(const std::string& maker, const Entry& entry, const World& world) const;
    // The next entry has been reversed, and made is what reverses that.
    void moved(const std::string& maker, bool redo, Entry made);
    // Takes off the next entry without reversing it.
    void skip(const std::string& maker, bool redo);

private:
    struct Stacks {
        std::vector<Entry> undo, redo;
    };

    std::map<std::string, Stacks> stacks; // by maker. An undo stack is what still stands, and outside's holds what was skipped.
};

} // namespace orrery
