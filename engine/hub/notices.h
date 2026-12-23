#pragma once

#include "command/command.h"
#include "core/id.h"
#include "core/json.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace orrery {

// Who wrote what, what each maker has been shown, and who is waiting to be told. Nothing here locks, so the caller has to.
class Notices {
public:
    void meet(const std::string& maker);     // one not met before has seen nothing
    std::vector<std::string> makers() const; // everyone met, by name

    // What an applied command wrote, under the seq it took.
    void wrote(const std::vector<Touch>& touched, const std::string& maker, uint64_t seq);
    void forget(Id object); // one that's been deleted
    // Who wrote last over the value at path, if that's somebody else and maker hasn't seen the write, and otherwise empty.
    // Ask before recording the write that replaces it. path is as object.set takes it.
    std::string unseen(Id object, const std::string& path, const std::string& maker) const;

    // Every object, as changes shows them: the writes after since and no later than seq.
    void saw(const std::string& maker, uint64_t since, uint64_t seq);
    void saw(const std::string& maker, Id object, uint64_t seq); // one object, as of seq
    void tell(const std::string& maker, Json notice);
    Json::List take(const std::string& maker); // the maker's waiting notices, which are then gone

private:
    struct Write {
        std::string maker;
        uint64_t seq;
    };

    struct Seen {
        uint64_t from = 0, to = 0;       // changes has shown the writes after from and no later than to
        std::map<Id, uint64_t> objects; // the seq at which object.get last showed each
    };

    std::map<Id, std::map<std::string, Write>> writes; // the latest at each path of an object
    std::map<std::string, Seen> seen;                  // by maker
    std::map<std::string, Json::List> waiting;
};

} // namespace orrery
