// The models one program has open. A thread imports them in the order they were asked for, through
// the cache, and leaves each new one for the caller's own thread to put in place.
#include "asset/models.h"

#include "asset/gltf.h"
#include "core/platform.h"
#include "project/links.h"

#include <algorithm>
#include <new>
#include <system_error>
#include <utility>

namespace orrery {

namespace disk = std::filesystem;


// What was left out of a model, as a sentence such as "1 skin and 1 clip were left out."
static std::string omitted(const std::vector<std::string>& skipped) {
    std::string said;

    for (size_t at = 0; at < skipped.size(); at++) {
        if (at > 0) {
            said += at + 1 == skipped.size() ? " and " : ", ";
        }

        said += skipped[at];
    }

    bool single = skipped.size() == 1 && skipped.front().starts_with("1 ");
    return said + (single ? " was left out." : " were left out.");
}


std::unique_ptr<Model> Models::Entry::promote() {
    if (!next) {
        return nullptr;
    }

    return std::exchange(model, std::move(next));
}


Models::Models(const Project& project, const Migrations& migrations, Cache& cache)
    : project(project), migrations(migrations), cache(cache) {
    thread = std::jthread([this](std::stop_token stop) { run(stop); });
}


// The model's entry, made and queued when nobody has asked before. guard has to be held.
Models::Entry& Models::ask(Id asset) {
    auto [place, added] = entries.try_emplace(asset);
    if (added) {
        queue.push_back(asset);
        asked.notify_one();
    }

    return place->second;
}


const Model* Models::find(Id asset) {
    std::unique_ptr<Model> old; // declared first, so it's freed after the lock is let go
    std::lock_guard lock(guard);

    Entry& entry = ask(asset);
    old = entry.promote();

    return entry.model.get();
}


Result<const Model*> Models::wait(Id asset) {
    std::unique_ptr<Model> old;
    std::unique_lock lock(guard);

    Entry& entry = ask(asset);
    settled.wait(lock, [&] { return entry.state == Entry::State::done; });
    old = entry.promote();

    if (entry.failure) {
        return *entry.failure;
    }

    return entry.model.get();
}


void Models::changed(Id asset) {
    std::lock_guard lock(guard);
    outdated = true;

    auto found = entries.find(asset);
    if (found == entries.end()) {
        return;
    }

    Entry& entry = found->second;
    if (entry.state == Entry::State::importing) {
        entry.state = Entry::State::again;
    }

    if (entry.state == Entry::State::done) {
        entry.state = Entry::State::queued;
        queue.push_back(asset);
        asked.notify_one();
    }
}


std::optional<Error> Models::fault(Id asset) const {
    std::lock_guard lock(guard);

    auto found = entries.find(asset);
    if (found == entries.end()) {
        return std::nullopt;
    }

    return found->second.failure;
}


std::vector<Error> Models::faults() const {
    std::lock_guard lock(guard);
    std::vector<Error> found;

    for (const auto& [asset, entry] : entries) {
        if (entry.failure) {
            found.push_back(*entry.failure);
            continue;
        }

        const Model* newest = entry.next ? entry.next.get() : entry.model.get();
        if (newest && !newest->skipped.empty()) {
            found.push_back({"unknown", entry.file, omitted(newest->skipped), "", ""});
        }
    }

    return found;
}


// The thread's work, until it's asked to stop. What's still queued then is left.
void Models::run(std::stop_token stop) {
    while (true) {
        Id asset;
        bool relist = false;

        {
            std::unique_lock lock(guard);
            asked.wait(lock, stop, [&] { return !queue.empty(); });
            if (stop.stop_requested()) {
                return;
            }

            asset = queue.front();
            queue.pop_front();
            entries.at(asset).state = Entry::State::importing;
            relist = std::exchange(outdated, false);
        }

        Imported imported = import(asset, relist, stop);

        // A stopped import isn't a fault.
        if (stop.stop_requested()) {
            return;
        }

        settle(asset, std::move(imported));
    }
}


// The model's file, from the project's folder. The list is kept, as reading it means reading every
// small file the project has.
Result<disk::path> Models::locate(Id asset, bool relist) {
    auto carrying = [&] { return std::ranges::equal_range(listed, asset, {}, &Asset::id); };
    auto gone = [&](const Asset& model) {
        std::error_code failed;
        return !disk::exists(project.root() / model.file, failed);
    };

    if (relist || carrying().empty() || std::ranges::any_of(carrying(), gone)) {
        listed = project.assets(migrations);
    }

    auto found = carrying();
    if (found.empty()) {
        const char* detail = "No model has this ID. Add the model, or pick another one.";
        return Error{"notFound", asset.text(), detail, "", ""};
    }

    auto spelled = [](const Asset& model) { return platform::spell(model.file.generic_wstring()); };

    // Either one could be the wrong model for half the people who merged, so neither is drawn.
    if (found.size() > 1) {
        std::string names;
        for (size_t at = 0; at < found.size(); at++) {
            if (at > 0) {
                names += at + 1 == found.size() ? " and " : ", ";
            }

            names += spelled(found[at]);
        }

        std::string together = found.size() == 2 ? " both" : " all";
        std::string detail = names + together + " have the ID " + asset.text();
        detail += ". Choose which keeps it, and give the others new ones.";
        return Error{"taken", spelled(found.front()), detail, "", ""};
    }

    return found.front().file;
}


// The baked model for a file, from the cache when it's there. The cache only saves time, so nothing
// it answers is a reason to fail.
Result<Model> Models::load(const disk::path& file, std::stop_token stop) {
    auto gltf = Gltf::open(file);
    if (!gltf.ok()) {
        return gltf.error();
    }

    // Declared in the if, so that an entry unpack refuses isn't still held while the model is baked
    // and kept again.
    if (auto kept = cache.find(gltf.value().key()); kept.ok()) {
        auto unpacked = unpack(kept.value());
        if (unpacked.ok()) {
            return unpacked;
        }
    }

    auto baked = gltf.value().bake(stop);

    // A bake that finished just as we were stopped isn't worth holding up closing to keep.
    if (baked.ok() && !stop.stop_requested()) {
        // The model is in hand, so a refusal here loses nothing but the time to bake it again.
        // Running out of memory is caught here as well as round the whole import, where it would
        // throw the model away.
        try {
            cache.keep(gltf.value().key(), pack(baked.value()));
        } catch (const std::bad_alloc&) {
            // Nothing to do: it's baked again next time.
        }
    }

    return baked;
}


// Finds a model's file and loads it. A refusal names the file from the project's folder.
Models::Imported Models::import(Id asset, bool relist, std::stop_token stop) {
    auto source = locate(asset, relist);
    if (!source.ok()) {
        return {source.error().path, source.error()};
    }

    std::string file = platform::spell(source.value().generic_wstring());

    // A model that has its ID is listed even when its source is a link, which would be read from
    // outside the project. The refusal names the link, as that's what somebody has to look at.
    auto reached = unlinked(project.root(), source.value());
    if (!reached.ok()) {
        return {file, reached.error()};
    }

    // A huge model can run out of memory, and an exception that left the thread would end the
    // program.
    try {
        auto model = load(project.root() / source.value(), stop);
        if (model.ok()) {
            return {file, std::move(model)};
        }

        Error error = model.error();
        error.path = file;
        return {file, error};
    } catch (const std::bad_alloc&) {
        const char* detail = "There wasn't memory enough to import this model. Simplify it.";
        return {file, Error{"range", file, detail, "", ""}};
    }
}


// Records what an import came to and wakes whoever waits. A model that changed in the meantime is
// queued again instead, as its file may have been read half written.
void Models::settle(Id asset, Imported imported) {
    std::unique_ptr<Model> made; // declared first, so what it ends up with is freed unlocked
    if (imported.model.ok()) {
        made = std::make_unique<Model>(std::move(imported.model.value()));
    }

    std::lock_guard lock(guard);
    Entry& entry = entries.at(asset);
    if (entry.state == Entry::State::again) {
        entry.state = Entry::State::queued;
        queue.push_back(asset);
        return;
    }

    entry.state = Entry::State::done;
    entry.file = std::move(imported.file);

    // Only next is written here, as a caller may be drawing with model.
    if (made) {
        entry.failure.reset();
        std::swap(entry.next, made);
    } else {
        entry.failure = imported.model.error();
    }

    settled.notify_all();
}

} // namespace orrery
