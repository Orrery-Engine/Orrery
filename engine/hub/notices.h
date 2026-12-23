#pragma once

#include "command/command.h"
#include "core/id.h"
#include "core/json.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace orrery {

// Who wrote what, what each maker has seen, and who is waiting to be told. Nothing here locks, so the caller has to.
class Notices {
public:
    void meet(const std::string& maker);     // one not met before has seen 0
    std::vector<std::string> makers() const; // everyone met, by name

    // What an applied command wrote, under the seq it took.
    void wrote(const std::vector<Touch>& touched, const std::string& maker, uint64_t seq);
    // Who wrote last over the value at path, if maker hasn't seen that write, and otherwise empty. Ask before recording the
    // write that replaces it. path is as object.set takes it.
    std::string unseen(Id object, const std::string& path, const std::string& maker) const;

    void saw(const std::string& maker, uint64_t seq);
    void tell(const std::string& maker, Json notice);
    Json::List take(const std::string& maker); // the maker's waiting notices, which are then gone

private:
    // By object and path, then the seq of each maker's latest write there. Every maker is kept, and not only the last one,
    // because an undo has to know of another's write that its own maker has since written over.
    std::map<std::pair<Id, std::string>, std::map<std::string, uint64_t>> writes;
    std::map<std::string, uint64_t> seen; // the seq each maker had seen at the end of its latest request
    std::map<std::string, Json::List> waiting;
};

} // namespace orrery
