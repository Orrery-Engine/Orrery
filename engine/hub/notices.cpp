#include "hub/notices.h"

#include <algorithm>

namespace orrery {

bool inside(const std::string& path, const std::string& wider) { return wider.empty() ? !path.empty() : path.starts_with(wider + "."); }

size_t sentSize(const Json& item) {
    // Spaces ahead of each line of an item, which is inside the reply, its result and the list.
    constexpr size_t indent = 6;
    const auto text = write(item);
    const auto lines = static_cast<size_t>(std::ranges::count(text, '\n'));

    // And one for the comma after it.
    return text.size() + indent * lines + 1;
}

void Notices::meet(const std::string& maker) { seen.try_emplace(maker); }

std::vector<std::string> Notices::makers() const {
    std::vector<std::string> names;
    for (const auto& [maker, shown] : seen) names.push_back(maker);
    return names;
}

void Notices::wrote(const std::vector<Touch>& touched, const std::string& maker, uint64_t seq) {
    for (const auto& touch : touched) {
        auto& paths = writes[touch.object];
        // This is now the latest write over everything inside its path, so the records there can go.
        std::erase_if(paths, [&](const auto& each) { return inside(each.first, touch.path); });
        paths[touch.path] = {maker, seq};
    }
}

void Notices::forget(Id object) {
    writes.erase(object);
    for (auto& [maker, shown] : seen) shown.objects.erase(object);
}

std::vector<Held> Notices::holders(const std::vector<Touch>& touched) const {
    std::vector<Held> held;
    for (const auto& touch : touched) {
        auto paths = writes.find(touch.object);
        if (paths == writes.end()) continue;
        Held one{touch.object, touch.path, "", {}};
        if (auto write = over(paths->second, touch.path)) one.holder = write->maker;
        for (const auto& [path, write] : paths->second)
            if (inside(path, touch.path)) one.narrower.emplace_back(path, write.maker);
        held.push_back(std::move(one));
    }
    return held;
}

void Notices::restore(const std::vector<Held>& held, uint64_t seq) {
    // All that goes, goes first, as one of these can be inside another.
    for (const auto& each : held)
        if (!each.holder.empty()) std::erase_if(writes[each.object], [&](const auto& record) { return inside(record.first, each.path); });
    for (const auto& each : held) {
        auto& paths = writes[each.object];
        // A value nobody had written stays down to whoever undid.
        if (!each.holder.empty()) paths[each.path] = {each.holder, seq};
        for (const auto& [path, maker] : each.narrower) paths[path] = {maker, seq};
    }
}

const Notices::Write* Notices::over(const std::map<std::string, Write>& paths, const std::string& path) {
    // A create writes the whole object, "", and an add or a remove the whole component, so those cover the value too. They're
    // looked up by their own names, as a prefix would let light cover lighting. The widest comes first, so that the narrower of
    // two with one seq wins, which is what an undo leaves.
    std::vector<std::string> covering{""};
    if (auto dot = path.find('.'); dot != std::string::npos) covering.push_back(path.substr(0, dot));
    covering.push_back(path);

    const Write* latest = nullptr;
    for (const auto& each : covering) {
        auto found = paths.find(each);
        if (found != paths.end() && (!latest || found->second.seq >= latest->seq)) latest = &found->second;
    }
    return latest;
}

std::vector<Loser> Notices::losers(Id object, const std::string& path, const std::string& maker) const {
    std::vector<Loser> found;
    auto paths = writes.find(object);
    if (paths == writes.end()) return found;

    // A maker never met, as outside never is, has seen nothing.
    static const Seen nothing;
    const auto met = seen.find(maker);
    const Seen& shown = met == seen.end() ? nothing : met->second;
    auto add = [&](const std::string& at, const Write& write) {
        // A maker's own write shows it nothing else, so it isn't recorded as seen. There's nothing to tell while it's the latest.
        if (write.maker == maker) return;
        if (write.seq > shown.from && write.seq <= shown.to) return;
        auto one = shown.objects.find(object);
        if (one != shown.objects.end() && write.seq <= one->second) return;
        for (const auto& each : found)
            if (each.maker == write.maker && inside(at, each.path)) return;
        found.push_back({write.maker, at});
    };
    if (const Write* latest = over(paths->second, path)) add(path, *latest);
    // The map is in path order, which puts a wider path ahead of everything inside it.
    for (const auto& [at, write] : paths->second)
        if (inside(at, path)) add(at, write);
    return found;
}

void Notices::saw(const std::string& maker, uint64_t since, uint64_t seq) {
    auto& shown = seen[maker];
    // A since past the end leaves a gap, and only the new part is kept. Somebody may be told once too often, which is the safe
    // side.
    shown.from = since > shown.to ? since : std::min(shown.from, since);
    shown.to = seq;
    // From 0, the range covers what an object.get had shown no later than seq, and nothing after it.
    if (shown.from == 0) std::erase_if(shown.objects, [&](const auto& mark) { return mark.second <= seq; });
}

void Notices::saw(const std::string& maker, Id object, uint64_t seq) {
    // A later write has a higher seq than the mark, so an object nobody has written needs none. A
    // scene read shows thousands.
    if (!writes.contains(object)) {
        return;
    }

    // The maker may have got the object again while a read of the whole scene was being laid out.
    auto& mark = seen[maker].objects[object];
    mark = std::max(mark, seq);
}

void Notices::tell(const std::string& maker, Json notice) { waiting[maker].push_back(std::move(notice)); }

bool Notices::fits(const std::string& maker, size_t room) const {
    auto found = waiting.find(maker);
    if (found == waiting.end()) {
        return true;
    }

    size_t used = 0;

    // It stops at the first that's over, as somebody long away can have thousands waiting.
    for (const auto& notice : found->second) {
        used += sentSize(notice);
        if (used > room) {
            return false;
        }
    }

    return true;
}

Json::List Notices::take(const std::string& maker, size_t room) {
    auto found = waiting.find(maker);
    if (found == waiting.end()) {
        return {};
    }

    Json::List& queued = found->second;
    Json::List taken;
    size_t used = 0;

    for (auto& notice : queued) {
        size_t size = sentSize(notice);

        // Only the first can be given short. A later one waits, and may have more room next time.
        if (taken.empty() && size > room) {
            notice.erase("yours");
            notice.erase("theirs");
            notice["big"] = true;
            size = sentSize(notice);
        }

        if (!taken.empty() && used + size > room) {
            break;
        }

        used += size;
        taken.push_back(std::move(notice));
    }

    queued.erase(queued.begin(), queued.begin() + static_cast<ptrdiff_t>(taken.size()));
    if (queued.empty()) {
        waiting.erase(found);
    }

    return taken;
}

} // namespace orrery
