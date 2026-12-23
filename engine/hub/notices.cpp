#include "hub/notices.h"

namespace orrery {

void Notices::meet(const std::string& maker) { seen.try_emplace(maker, 0); }

std::vector<std::string> Notices::makers() const {
    std::vector<std::string> names;
    for (const auto& [maker, seq] : seen) names.push_back(maker);
    return names;
}

void Notices::wrote(const std::vector<Touch>& touched, const std::string& maker, uint64_t seq) {
    for (const auto& touch : touched) writes[{touch.object, touch.path}][maker] = seq;
}

std::string Notices::unseen(Id object, const std::string& path, const std::string& maker) const {
    // A create writes the whole object, "", and an add or a remove the whole component, so those cover the value too. They're
    // looked up by their own names, as a prefix would let light cover lighting.
    std::vector<std::string> covering{"", path};
    if (auto dot = path.find('.'); dot != std::string::npos) covering.push_back(path.substr(0, dot));

    std::string writer;
    uint64_t latest = 0;
    for (const auto& each : covering) {
        auto found = writes.find({object, each});
        if (found == writes.end()) continue;
        for (const auto& [name, seq] : found->second)
            if (seq > latest) {
                writer = name;
                latest = seq;
            }
    }
    // The maker's own writes are never later than what it has seen.
    return latest > seen.at(maker) ? writer : "";
}

void Notices::saw(const std::string& maker, uint64_t seq) { seen[maker] = seq; }

void Notices::tell(const std::string& maker, Json notice) { waiting[maker].push_back(std::move(notice)); }

Json::List Notices::take(const std::string& maker) {
    auto found = waiting.extract(maker);
    return found ? std::move(found.mapped()) : Json::List{};
}

} // namespace orrery
