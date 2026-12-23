#include "hub/notices.h"

namespace orrery {

void Notices::meet(const std::string& maker) { seen.try_emplace(maker); }

std::vector<std::string> Notices::makers() const {
    std::vector<std::string> names;
    for (const auto& [maker, shown] : seen) names.push_back(maker);
    return names;
}

void Notices::wrote(const std::vector<Touch>& touched, const std::string& maker, uint64_t seq) {
    for (const auto& touch : touched) {
        auto& paths = writes[touch.object];
        // This is now the latest write over everything under its path, so the records there can go. "" is the whole object,
        // and the dot keeps light from taking lighting with it.
        std::erase_if(paths, [&](const auto& each) { return touch.path.empty() || each.first.starts_with(touch.path + "."); });
        paths[touch.path] = {maker, seq};
    }
}

void Notices::forget(Id object) {
    writes.erase(object);
    for (auto& [maker, shown] : seen) shown.objects.erase(object);
}

std::string Notices::unseen(Id object, const std::string& path, const std::string& maker) const {
    auto paths = writes.find(object);
    if (paths == writes.end()) return "";

    // A create writes the whole object, "", and an add or a remove the whole component, so those cover the value too. They're
    // looked up by their own names, as a prefix would let light cover lighting.
    std::vector<std::string> covering{"", path};
    if (auto dot = path.find('.'); dot != std::string::npos) covering.push_back(path.substr(0, dot));

    const Write* latest = nullptr;
    for (const auto& each : covering) {
        auto found = paths->second.find(each);
        if (found != paths->second.end() && (!latest || found->second.seq > latest->seq)) latest = &found->second;
    }
    // A maker's own write shows it nothing else, so it isn't recorded as seen. There's nothing to tell while it's the latest.
    if (!latest || latest->maker == maker) return "";

    const auto& shown = seen.at(maker);
    auto one = shown.objects.find(object);
    auto upTo = one != shown.objects.end() ? one->second : shown.all;
    return latest->seq > upTo ? latest->maker : "";
}

void Notices::saw(const std::string& maker, uint64_t seq) { seen[maker] = {seq, {}}; }

void Notices::saw(const std::string& maker, Id object, uint64_t seq) { seen[maker].objects[object] = seq; }

void Notices::tell(const std::string& maker, Json notice) { waiting[maker].push_back(std::move(notice)); }

Json::List Notices::take(const std::string& maker) {
    auto found = waiting.extract(maker);
    return found ? std::move(found.mapped()) : Json::List{};
}

} // namespace orrery
