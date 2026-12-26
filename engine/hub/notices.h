#pragma once

#include "command/command.h"
#include "core/id.h"
#include "core/json.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace orrery {

// Whether path is within the wider one. "" is the whole object and light holds light.lumens, but not lighting.level.
bool inside(const std::string& path, const std::string& wider);

// The bytes an item of a list in a reply's result takes as it's sent, where indenting makes every
// line longer.
size_t sentSize(const Json& item);

// Who had written a value before a command wrote over it, for an undo of the command to give it back to.
struct Held {
    Id object;
    std::string path;
    std::string holder;                                        // empty if nobody had
    std::vector<std::pair<std::string, std::string>> narrower; // each path written inside it, and by whom
};

// A maker whose write hasn't been seen by whoever is about to take it away, and the path of that write.
struct Loser {
    std::string maker, path;
};

// Who wrote what, what each maker has been shown, and who is waiting to be told. Nothing here locks, so the caller has to.
class Notices {
public:
    void meet(const std::string& maker);     // one not met before has seen nothing
    std::vector<std::string> makers() const; // everyone met, by name

    // What an applied command wrote, under the seq it took.
    void wrote(const std::vector<Touch>& touched, const std::string& maker, uint64_t seq);
    void forget(Id object);                                             // one that's been deleted
    std::vector<Held> holders(const std::vector<Touch>& touched) const; // ask before recording the write
    void restore(const std::vector<Held>& held, uint64_t seq);          // under the seq of the undo
    // Who loses something maker hasn't seen if maker replaces or removes what's at path, a Touch's path. Nobody is named for
    // a path inside one they're already named for. Ask before recording the write.
    std::vector<Loser> losers(Id object, const std::string& path, const std::string& maker) const;

    // Every object, as changes shows them: the writes after since and no later than seq.
    void saw(const std::string& maker, uint64_t since, uint64_t seq);
    // One object, as of seq. It never takes back what a later look showed.
    void saw(const std::string& maker, Id object, uint64_t seq);
    void tell(const std::string& maker, Json notice);
    // Whether all of the maker's waiting notices fit in room bytes.
    bool fits(const std::string& maker, size_t room) const;
    // The oldest of the maker's waiting notices that fit in room bytes, which are then gone. The rest
    // wait. One too big for the room by itself is given without yours and theirs, and with big.
    Json::List take(const std::string& maker, size_t room);

private:
    struct Write {
        std::string maker;
        uint64_t seq;
    };

    struct Seen {
        uint64_t from = 0, to = 0;      // changes has shown the writes after from and no later than to
        std::map<Id, uint64_t> objects; // the seq at which object.get last showed each
    };

    // The latest write over the value at path, or null if nobody has written it.
    static const Write* over(const std::map<std::string, Write>& paths, const std::string& path);

    std::map<Id, std::map<std::string, Write>> writes; // the latest at each path of an object
    std::map<std::string, Seen> seen;                  // by maker
    std::map<std::string, Json::List> waiting;
};

} // namespace orrery
