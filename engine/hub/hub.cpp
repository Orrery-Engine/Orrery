#include "hub/hub.h"

#include "command/move.h"
#include "command/title.h"

#include "core/hash.h"
#include "core/platform.h"
#include "project/files.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <ranges>
#include <set>
#include <system_error>
#include <utility>

namespace orrery {

namespace disk = std::filesystem;

// In changes. A client further behind than this reads the project again, and the log stays a bounded size.
constexpr size_t logLimit = 100'000;
// In ms. The most a call to changes holds on for, so that a client that has gone frees its thread.
constexpr int64_t waitLimit = 30'000;
// In bytes, out of textLimit. scene.read and changes leave it for the rest of the JSON-RPC reply and
// for the notices run puts on it.
constexpr size_t replyRoom = 64 * 1024;
// In bytes, kept back from an answer for the reply around it.
constexpr size_t envelopeRoom = 1024;
// In bytes, the least any answer has for its notices.
constexpr size_t rideRoom = replyRoom - envelopeRoom;

// In characters. The longest name a command can give its step.
constexpr size_t stepLimit = 64;
static const std::string stepNote = "Optional. Text of 64 characters at most. Commands in a row under the same one undo as one.";

// A method the hub adds to the ones in Commands.
struct Own {
    const char* note;
    Json::Map params; // each with a note
    bool writes;      // one that does is only run by whoever holds the claim
};

static const std::map<std::string, Own, std::less<>> own = {
    {"changes",
     {"Lists what has been applied after since. When that's more than an answer holds, the list stops early, more is true and seq "
      "is that of the last one listed, so ask again from there. One change too big to give at all is refused as stale. "
      "Each has title, a few words for what was done, such as Delete Lamp, with the name the object had then. A name over 40 "
      "characters is cut there and ends with three dots. "
      "Each has at, in seconds since 1970 UTC. One that took another maker's value "
      "has replaced, a list with a map for each value: by (that maker), object, path and value. seq counts from 0 again when "
      "the hub is restarted, so pass back the hub that came with it, and a seq from a stopped hub is refused as stale. A client "
      "that holds a scene goes on from the seq and hub scene.read gave it. One that "
      "starts from the seq in status hasn't been shown anything older, and may be sent a notice about a value it already knew. "
      "Ask from 0 to avoid that.",
      {{"since", "A seq, 0 or more."},
       {"hub", "The hub given in the same answer as since. orrery needs it when since is above 0. Optional otherwise."},
       {"wait", "Optional. Milliseconds to wait for a change, 30000 at most."}},
      false}},
    {"history",
     {"Gives the titles of your next undo and redo, as undo and redo, each empty when there's none. It doesn't say whether "
      "either would be refused.",
      {},
      false}},
    {"notices",
     {"Gives your notices. Each is a value of yours that another maker replaced or deleted before seeing it. theirs is what's "
      "there now. When nothing is, because the object or component went, gone is true and there's no theirs. The oldest come "
      "first, as many as an answer holds, and the rest wait for the next. One too big for its answer has big true and no yours "
      "or theirs, and object.get gives what's there now.",
      {},
      false}},
    {"presence.join",
     {"Gives the name an editor is to go by, and its slot. An editor calls this once when it opens and uses that name from then "
      "on. It has to tell a camera at least every 3 seconds from the join, or the name can be given to somebody else. A maker "
      "with no camera, such as an agent, keeps its name from editors for 30 seconds after it was last heard from.",
      {},
      false}},
    {"presence.list",
     {"Lists where the makers are, by name, with each one's slot and age in seconds, and its scene, camera, selection, trail and "
      "saying when there's something in them. It isn't a way to learn what changed. changes is.",
      {},
      false}},
    {"presence.say",
     {"Says what you're doing, for the others to read beside your marker.", {{"text", "120 characters at most. Empty clears it."}}, false}},
    {"presence.tell",
     {"Says where you are, and gives where the other makers are, as presence.list does. It says all of it afresh, so what you "
      "leave out is empty from then on.",
      {{"scene", "Optional. A scene's ID or name."},
       {"camera", "Optional. A map of centre (three numbers), distance, turn, tilt and angle."},
       {"selection", "Optional. A list of object IDs, 256 at most."}},
      false}},
    {"redo",
     {"Puts back what your last undo took away. A change that an edit made outside the hub stands in the way of is skipped, and "
      "skipped says so.",
      {},
      true}},
    {"scene.create",
     {"Makes a scene.", {{"name", "Text."}, {"step", "Optional. It does nothing here, as a new scene can't be undone."}}, true}},
    {"scene.list", {"Lists the scenes, each with its ID, name and number of objects.", {}, false}},
    {"scene.read",
     {"Gives a scene whole, with its hash, the seq that's true at and the hub's name. Follow changes from that seq, passing both "
      "seq and hub, to miss none and apply none twice.",
      {{"scene", "A scene's ID or name."}},
      false}},
    {"status",
     {"Gives the seq, the hub's name, the makers, the problems in the files and the memory in use. To follow changes from here, "
      "pass both seq and hub.",
      {},
      false}},
    {"undo",
     {"Takes back your last change. A change that an edit made outside the hub stands in the way of is skipped, and skipped says so.",
      {},
      true}},
};

// What the world holds at a Touch's path, with a component or a whole object laid out as its file has it. Nothing if there's
// no value there, as after a remove, which leaves a record of who removed it.
static std::optional<Json> held(const World& world, Id object, const std::string& path, const Migrations& migrations) {
    if (!world.has(object)) return {};
    if (path == "name") return Json(world.name(object));
    if (path == "parent") {
        auto parent = world.parent(object);
        return parent ? Json(parent.text()) : Json();
    }
    if (auto dot = path.find('.'); dot != std::string::npos) {
        auto value = world.get(object, path.substr(0, dot), path.substr(dot + 1));
        if (!value.ok()) return {};
        return value.value();
    }
    auto record = take(world, object, migrations);
    if (!record.ok()) return {};
    auto file = parse(writeObject(record.value()));
    if (!file.ok()) return {};
    if (path.empty()) return file.value();
    if (!file.value().has(path)) return {};
    return std::as_const(file.value())[path];
}

static Error invalid(std::string path, std::string want) {
    return {"invalid", std::move(path), "A param is missing or isn't what goes there.", std::move(want), ""};
}

// The step a command says it belongs to, empty when it names none.
static Result<std::string> stepped(const Json& params) {
    if (!params.has("step")) {
        return std::string();
    }
    if (!params["step"].isText()) {
        return Error{"mismatch", "step", "That isn't the kind of value that goes here.", "text", ""};
    }

    // Every byte of UTF-8 starts a character, apart from those that begin with the bits 10.
    const auto& text = params["step"].asText();
    const auto starts = [](char byte) { return (byte & 0xC0) != 0x80; };
    const auto length = static_cast<size_t>(std::ranges::count_if(text, starts));

    if (length > stepLimit) {
        return Error{"range", "step", "That's too long for a step's name. Say it shorter.",
                     "at most " + std::to_string(stepLimit) + " characters", std::to_string(length)};
    }

    return text;
}


// Whether there's something on disk there, or the disk couldn't say.
static bool occupied(const disk::path& file) {
    std::error_code failed;
    return disk::status(file, failed).type() != disk::file_type::not_found;
}

Hub::Hub(Project project, const Schema& schema, const Migrations& migrations)
    : project(std::move(project)), schema(schema), migrations(migrations), commands(schema, migrations, prefabs), nowhere(schema) {}

Result<std::unique_ptr<Hub>> Hub::open(const disk::path& workspace, const Schema& schema, const Migrations& migrations) {
    auto project = Project::open(workspace);
    if (!project.ok()) return project.error();
    std::unique_ptr<Hub> hub(new Hub(std::move(project.value()), schema, migrations));
    const auto& files = hub->project;

    // validate finds every file that's at fault, and what's left to add is what a world won't take.
    hub->faults = validate(files, schema, migrations);
    for (const auto& document : files.contents().documents)
        if (document.kind == "scene") hub->folders.push_back(document.scene);

    hub->prefabs = readPrefabs(files, schema, migrations);
    for (const auto& scene : files.scenes(migrations)) {
        auto world = std::make_unique<World>(schema);
        auto gathered = gather(files, scene.id, schema, migrations, hub->prefabs);
        for (const auto& record : ordered(std::move(gathered.records))) {
            // An object's scene is found from its ID alone, so the later of two loses. validate has listed both.
            if (hub->holding(record.id)) continue;
            // An instance's inner objects take IDs too. gather only gives an instance whose prefab it has.
            auto elsewhere = [&](Id inner) { return static_cast<bool>(hub->holding(inner)); };
            if (record.prefab && std::ranges::any_of(derived(hub->prefabs.at(record.prefab), record.id), elsewhere)) continue;
            auto loaded = put(*world, record, hub->prefabs);
            if (loaded.ok()) {
                hub->known[hub->place(scene.id, record.id)].hash = gathered.hashes.at(record.id);
                continue;
            }
            const auto& refusal = loaded.error();
            hub->faults.push_back({hub->place(scene.id, record.id), 0, refusal.code, refusal.path, refusal.detail});
        }
        hub->scenes.emplace(scene.id, Opened{scene.name, std::move(world)});
    }
    // A file at fault that didn't load is one the world couldn't take.
    for (const auto& fault : hub->faults)
        if (fault.file.find("/objects/") != std::string::npos && !hub->known.contains(fault.file)) hub->known[fault.file].broken = true;
    return hub;
}

Result<Json> Hub::describe(const Commands& commands, const Json& params) {
    for (const auto& [name, value] : params.asMap())
        if (name != "method" && name != "component")
            return Error{"unknown", name, "describe takes method or component. Check the spelling.", "", ""};
    if (params.has("method") && params.has("component")) return invalid("component", "method or component, one at a time");

    if (params.has("component")) {
        auto found = commands.describe(params);
        if (!found.isNull()) return found;
        return Error{"unknown", "component", "There's no component by that name. describe lists them.", "", params["component"].asText()};
    }
    if (!params.has("method")) {
        auto all = commands.describe(params);
        for (const auto& [name, method] : own) all["methods"][name] = method.note;
        return all;
    }

    const auto& name = params["method"].asText();
    if (auto method = own.find(name); method != own.end()) return Json(method->second.params);
    auto found = commands.describe(params);
    if (found.isNull()) return Error{"unknown", "method", "There's no method by that name. describe lists them.", "", name};
    // object() takes scene off these two before apply sees it.
    if (name == "object.create") found["scene"] = "A scene's ID or name. Needed when there's no parent.";
    if (name == "object.list") found["scene"] = "Optional. A scene's ID or name, to list only that scene.";
    // And step off any that writes.
    if (commands.writes(name)) {
        found["step"] = stepNote;
    }
    return found;
}

bool Hub::writes(const Commands& commands, std::string_view method) {
    auto found = own.find(method);
    return found == own.end() ? commands.writes(method) : found->second.writes;
}

Result<Json> Hub::run(const Command& command) {
    if (command.maker.empty()) return Error{"invalid", "maker", "Every command says who sent it. Set maker.", "", ""};
    if (command.maker == outsideMaker)
        return Error{"invalid", "maker", "That name is the hub's own, for edits made to the files. Pick another.", "", command.maker};

    std::unique_lock lock(guard);
    notices.meet(command.maker);
    auto result = answer(command, lock);
    if (result.ok()) {
        // A refusal has nowhere to carry notices, and they wait.
        // The answer is measured only when the notices might not all go on it, as that takes a while.
        size_t room = rideRoom;
        if (!notices.fits(command.maker, rideRoom)) {
            const size_t used = sentSize(result.value()) + envelopeRoom;
            room = std::max(rideRoom, textLimit - std::min(used, textLimit));
        }
        // Notices wait through presence.join too, as the one asking may be a second editor still going
        // by another maker's name.
        if (command.method != "presence.join") {
            auto waiting = notices.take(command.maker, room);
            if (command.method == "notices" || !waiting.empty()) result.value()["notices"] = std::move(waiting);
        }
    }
    return result;
}

Result<Json> Hub::answer(const Command& command, std::unique_lock<std::mutex>& lock) {
    if (auto method = own.find(command.method); method != own.end())
        for (const auto& [name, value] : command.params.asMap())
            if (!method->second.params.contains(name))
                return Error{"unknown", name, "The method has no param by that name. Take it out or check the spelling.", "", ""};

    if (command.method == "changes") return changes(command, lock);
    if (command.method == "history") return history(command.maker);
    // run puts the list on, as it does on any result.
    if (command.method == "notices") return Json(Json::Map());
    if (command.method == "scene.create") return createScene(command);
    if (command.method == "scene.list") return listScenes();
    if (command.method == "scene.read") return readScene(command, lock);
    if (command.method == "status") return status();
    if (command.method.starts_with("presence.")) return present(command);
    if (command.method == "undo" || command.method == "redo") return revert(command);
    return object(command);
}

uint64_t Hub::seq() const {
    std::lock_guard lock(guard);
    return latest;
}

uint64_t Hub::hash(Id scene) const {
    std::lock_guard lock(guard);
    return orrery::hash(*scenes.at(scene).world);
}

void Hub::release() {
    std::lock_guard lock(guard);
    released = true;
    arrived.notify_all();
}

std::vector<Problem> Hub::problems() const {
    std::lock_guard lock(guard);
    return faults;
}

Result<Json> Hub::object(const Command& command) {
    const bool creating = command.method == "object.create", listing = command.method == "object.list";
    const bool extracting = command.method == "prefab.create";
    const Json& params = command.params;
    Command sent = command;

    // step is the hub's own. It comes off before apply, the log or anybody else sees the command.
    std::string step;
    if (commands.writes(sent.method) && params.has("step")) {
        auto given = stepped(params);
        if (!given.ok()) {
            return given.error();
        }
        step = std::move(given.value());
        sent.params.erase("step");
    }

    // The object a command names decides its scene.
    const std::string key = creating ? "parent" : listing ? "under" : extracting ? "from" : "id";
    const bool pointed = creating ? !params[key].isNull() : params.has(key);
    auto target = Id::parse(params[key].asText());
    Id scene = target.ok() ? holding(target.value()) : Id{};

    // Only these two take a scene. Any other method keeps it, and apply refuses it.
    if ((creating || listing) && params.has("scene")) {
        auto wanted = named(params["scene"]);
        if (!wanted.ok()) return wanted.error();
        if (scene && scene != wanted.value())
            return Error{"invalid", "scene", "The object it goes under is in another scene. Leave scene out.", scene.text(),
                         wanted.value().text()};
        if (!pointed) scene = wanted.value();
        sent.params.erase("scene");
    }

    if (creating) {
        if (!pointed && !scene) return invalid("scene", "a scene's ID or name, or else a parent");
        // Written in before apply, so that the log holds the ID the object got.
        if (sent.params.isMap() && !sent.params.has("id")) sent.params["id"] = Id::make(Id::Kind::object, ids).text();
    }
    if (extracting && sent.params.isMap() && !sent.params.has("id")) sent.params["id"] = Id::make(Id::Kind::prefab, ids).text();

    if (listing && !scene && !pointed) return listAll(sent);
    if (!scene) {
        // No scene has what it names. apply says so in its own words, and can't succeed in a world with nothing in it.
        return commands.apply(nowhere, sent, ids).error();
    }

    if (!commands.writes(sent.method)) {
        auto read = commands.apply(*scenes.at(scene).world, sent, ids);
        if (!read.ok()) return read.error();
        // object.get shows the whole object. The other reads show too little of one to count.
        if (sent.method == "object.get") notices.saw(sent.maker, target.value(), latest);
        // A read moves a trail, and spec rule 8 has a read change no state. Presence is no part of that state: it takes no
        // seq, is written to no file, and isn't in changes or in a scene's hash.
        if (pointed) presence.touched(sent.maker, scene, target.value(), platform::now());
        return std::move(read.value().result);
    }

    // Written in before apply, so that the log holds only what the move changed, and so that losses
    // knows what's about to go. A refusal is left for apply to word.
    if (sent.method == "object.move") {
        if (auto parts = movedParts(*scenes.at(scene).world, sent.params); parts.ok()) {
            sent.params["transform"] = std::move(parts.value());
        }
    }

    auto lost = losses(*scenes.at(scene).world, sent);
    // Asked before the command goes in, as it's the world as the entry was left that counts.
    const bool joining = stacks.joins(sent.maker, step, scene, *scenes.at(scene).world);
    auto done = commit(scene, {sent}, replaced(lost));
    if (!done.ok()) return done.error();
    done.value().reverse.step = std::move(step);
    if (joining) {
        stacks.join(sent.maker, std::move(done.value().reverse));
    } else {
        stacks.did(sent.maker, std::move(done.value().reverse));
    }
    tell(scene, lost, sent.maker);
    // The parent an object.create names goes first, so that the new object is the newest in the trail.
    if (pointed) presence.touched(sent.maker, scene, target.value(), platform::now());
    if (creating) presence.touched(sent.maker, scene, Id::parse(sent.params["id"].asText()).value(), platform::now());

    Json result = std::move(done.value().result);
    result["seq"] = latest;
    // A set takes one value, so it has one loser at most.
    if (sent.method == "object.set" && !lost.empty())
        result["replaced"] = Json::Map{{"by", lost.front().maker}, {"value", lost.front().yours}};
    return result;
}

std::vector<Hub::Loss> Hub::losses(const World& world, const Command& command) const {
    const bool deleting = command.method == "object.delete";
    std::vector<std::string> paths; // as Touch names them, and "" for the whole of what a delete takes
    if (command.method == "object.set") {
        paths = {command.params["path"].asText()};
    } else if (command.method == "object.remove") {
        paths = {command.params["component"].asText()};
    } else if (command.method == "object.move") {
        paths = {"parent"};
        for (const auto& [name, value] : command.params["transform"].asMap()) {
            paths.push_back("transform." + name);
        }
    } else if (deleting) {
        paths = {""};
    } else {
        return {};
    }

    const Id target = Id::parse(command.params["id"].asText()).value();
    std::vector<Loss> lost;
    for (auto object : deleting ? subtree(world, target) : std::set<Id>{target})
        for (const auto& path : paths)
            for (auto& loser : notices.losers(object, path, command.maker))
                if (auto yours = held(world, object, loser.path, migrations))
                    lost.push_back({std::move(loser.maker), object, std::move(loser.path), std::move(*yours)});
    return lost;
}

void Hub::tell(Id scene, const std::vector<Loss>& lost, const std::string& by) {
    for (const auto& loss : lost) {
        if (loss.maker == outsideMaker) continue; // nobody collects its notices
        Json notice = Json::Map{{"object", loss.object.text()}, {"path", loss.path}, {"yours", loss.yours}, {"by", by}, {"seq", latest}};
        if (auto theirs = held(*scenes.at(scene).world, loss.object, loss.path, migrations))
            notice["theirs"] = std::move(*theirs);
        else
            notice["gone"] = true;
        notices.tell(loss.maker, std::move(notice));
    }
}

// What a command took from other makers, as a list by object and then path, which is the order losses
// finds them in. Null when it took nothing.
Json Hub::replaced(const std::vector<Loss>& lost) {
    if (lost.empty()) {
        return {};
    }

    Json::List every;

    for (const auto& loss : lost) {
        every.push_back(Json::Map{{"by", loss.maker}, {"object", loss.object.text()}, {"path", loss.path}, {"value", loss.yours}});
    }

    return every;
}

Result<Json> Hub::listAll(const Command& command) {
    // Against an empty world first, so that a bad param is refused when there are no scenes too.
    auto checked = commands.apply(nowhere, command, ids);
    if (!checked.ok()) return checked.error();

    std::map<std::string, Json> found; // IDs sort the same as text
    for (const auto& [id, scene] : scenes) {
        const Json listed = commands.apply(*scene.world, command, ids).value().result;
        for (const auto& each : listed["objects"].asList()) found.emplace(each["id"].asText(), each);
    }
    Json::List objects;
    for (auto& [id, each] : found) objects.push_back(std::move(each));
    return Json(Json::Map{{"objects", std::move(objects)}});
}

Result<Json> Hub::revert(const Command& command) {
    const bool redo = command.method == "redo";
    const auto* entry = stacks.next(command.maker, redo);
    if (!entry) return Error{"notFound", "", redo ? "There's nothing to redo." : "There's nothing to undo.", "", ""};
    const World& world = *scenes.at(entry->scene).world;
    auto allowed = stacks.allows(command.maker, *entry, world);
    if (!allowed.ok()) return allowed.error();

    // A result and not an Error, which would tell a maker that nothing moved, and the stack did.
    if (const Id object = allowed.value()) {
        const auto name = world.has(object) ? world.name(object) : object.text();
        const auto next = redo ? "Redo again for the one after it." : "Undo again for the one before it.";
        const auto sentence = "Your change to " + name + " was skipped, as an edit made outside the hub since stands in its way. " + next;
        stacks.skip(command.maker, redo);
        return Json(Json::Map{{"seq", latest}, {"skipped", sentence}});
    }

    // Both are read before the entry leaves its stack. The first command that reverses it names the
    // object it was about. touched doesn't say which that is, as a delete lists what went by ID.
    const Id in = entry->scene;
    const Id changed = Id::parse(entry->commands.front().params["id"].asText()).value();
    const Wording called = entry->wording;
    const std::set<Id> about = entry->about;

    // A refusal from here leaves the entry where it is, to be tried again.
    auto done = commit(in, entry->commands, {});
    if (!done.ok()) return done.error();
    notices.restore(entry->held, latest);
    // What went in has a title of its own, such as Create Lamp, and the stack keeps the one the maker knows.
    done.value().reverse.wording = called;
    done.value().reverse.about = about;
    stacks.moved(command.maker, redo, std::move(done.value().reverse));
    presence.touched(command.maker, in, changed, platform::now());
    return Json(Json::Map{{"seq", latest}});
}

Result<Hub::Committed> Hub::commit(Id scene, const std::vector<Command>& wanted, const Json& took) {
    World& world = *scenes.at(scene).world;
    std::vector<Applied> done;
    std::vector<Wording> wordings; // one for each, as each is named from the world before it
    auto back = [&] { unapply(world, done); };

    // IDs whose files an earlier command of this list will remove. Their files are still there, as none is touched until
    // every command has gone in.
    std::set<Id> freed;
    auto refuse = [&](const char* path, Id id, const char* detail) {
        back();
        return Error{"taken", path, detail, "", id.text()};
    };
    for (const auto& command : wanted) {
        // Saving would leave out an override that equals the old prefab's value, and the value would change at the next start.
        if (auto stale = outdated(world, command)) {
            back();
            return *stale;
        }

        const bool creating = command.method == "object.create", extracting = command.method == "prefab.create";
        if (creating) {
            auto id = Id::parse(command.params["id"].asText());
            if (id.ok() && !freed.contains(id.value()) && taken(id.value()))
                return refuse("id", id.value(),
                              "An object or a file already has that ID, or the disk couldn't say. Leave id out to get a new one.");
        }

        if (extracting) {
            auto id = Id::parse(command.params["id"].asText());
            if (id.ok() && occupied(project.root() / Project::prefabFile(id.value())))
                return refuse("id", id.value(), "A file already has that ID, or the disk couldn't say. Leave id out to get a new one.");
        }

        // Asked before it goes in, while what it deletes or renames still has its name.
        wordings.push_back(wording(command, world));

        auto step = commands.apply(world, command, ids);
        if (!step.ok()) {
            back();
            return step.error();
        }
        done.push_back(std::move(step.value()));
        freed.insert(done.back().erased.begin(), done.back().erased.end());

        // An instance's inner objects take IDs too. apply has seen to this scene's world, and not to the others or the disk.
        if (!creating && !extracting) continue;
        const Id instance = done.back().saved.front();
        const auto origin = world.origin(instance);
        if (!origin) continue;
        const auto& prefab = done.back().prefab ? *done.back().prefab : prefabs.at(origin->prefab);
        for (auto each : derived(prefab, instance))
            if (!freed.contains(each) && taken(each, scene))
                return refuse(extracting ? "from" : "id", each,
                              "An object or a file already has an ID that this instance would give one of its objects.");
    }

    // Only prefab.create makes one, and it's never one of a list, which holds inverses.
    const auto& prefab = done.front().prefab;
    if (prefab) {
        const auto size = writePrefab(*prefab).size();
        if (size > textLimit) {
            back();
            return Error{"invalid", "", "The prefab's file would be too big to load again. Make it of less.",
                         "at most " + std::to_string(textLimit) + " bytes", std::to_string(size) + " bytes"};
        }
    }

    std::set<Id> changed;
    for (const auto& step : done) {
        changed.insert(step.saved.begin(), step.saved.end());
        changed.insert(step.erased.begin(), step.erased.end());
    }
    // Every file is measured before the disk is touched, as one too big could be saved and never loaded again.
    for (auto object : changed) {
        if (!world.has(object)) continue;
        auto record = take(world, object, migrations);
        if (!record.ok()) {
            back();
            return record.error();
        }
        auto size = writeObject(record.value()).size();
        if (size > textLimit) {
            back();
            return Error{"invalid", "", "The object's file would be too big to load again. Make its values smaller.",
                         "at most " + std::to_string(textLimit) + " bytes", std::to_string(size) + " bytes"};
        }
    }

    // Saving over what somebody typed into a file would lose it with nobody told.
    for (auto object : changed) {
        auto same = unchanged(scene, object);
        if (same.ok()) continue;
        back();
        return same.error();
    }

    // Before the object files, so that no instance is on disk whose prefab never arrived.
    if (prefab) {
        auto saved = project.savePrefab(*prefab);
        if (!saved.ok()) {
            back();
            return saved.error();
        }
    }

    // New files, then files written over, then files erased, so a stopped hub loses no object. A prefab.create leaves its
    // instance beside old files, and its undo leaves children beside the instance, and validate names both. Once the undo
    // has written over the instance, every child is already there.
    auto turn = [&](Id object) {
        if (!world.has(object)) return 2;
        const auto found = known.find(place(scene, object));
        return found != known.end() && found->second.hash ? 1 : 0;
    };
    // Worked out before anything is stored, as store changes known.
    std::vector<Id> order(changed.begin(), changed.end());
    std::ranges::stable_sort(order, {}, turn);

    std::vector<Id> written;
    for (auto object : order) {
        auto stored = store(scene, object);
        if (stored.ok()) {
            written.push_back(object);
            continue;
        }
        back();
        // Last written goes back first, or a hub stopped here could lose what the order above keeps.
        for (auto each : written | std::views::reverse) {
            auto restored = store(scene, each);
            if (restored.ok()) continue;
            const auto& error = restored.error();
            faults.push_back({place(scene, each), 0, error.code, "",
                              "It couldn't be put back after a command failed, so it no longer matches the hub. " + error.detail});
        }
        if (prefab) {
            auto erased = project.erasePrefab(prefab->id);
            if (!erased.ok())
                faults.push_back({platform::spell(Project::prefabFile(prefab->id).generic_wstring()), 0, erased.error().code, "",
                                  "It was written for a command that then failed, and couldn't be taken away. " + erased.error().detail});
        }
        return stored.error();
    }

    // Kept from now on, an undo too, as another maker may place it.
    if (prefab) prefabs.emplace(prefab->id, *prefab);

    Committed made{std::move(done.front().result), {}};
    auto& reverse = made.reverse;
    reverse.scene = scene;
    for (auto step = done.rbegin(); step != done.rend(); ++step)
        reverse.commands.insert(reverse.commands.end(), step->inverse.begin(), step->inverse.end());
    for (const auto& step : done) reverse.touched.insert(reverse.touched.end(), step.touched.begin(), step.touched.end());
    reverse.held = notices.holders(reverse.touched);
    reverse.wording = wordings.front();
    for (const auto& command : wanted) {
        const char* key = command.method == "prefab.create" ? "from" : "id";
        reverse.about.insert(Id::parse(command.params[key].asText()).value());
    }

    for (size_t each = 0; each < wanted.size(); each++) record(scene, wanted[each], done[each], took, title(wordings[each], 1));
    reverse.seq = latest;
    return made;
}

// The refusal for a write to an instance of this prefab, while the prefab's file is listed as stale.
std::optional<Error> Hub::outdated(Id prefab) const {
    const auto file = platform::spell(Project::prefabFile(prefab).generic_wstring());
    for (const auto& fault : faults)
        if (fault.code == "stale" && fault.file == file) return Error{"stale", "", fault.detail, "", prefab.text()};

    return {};
}


// The same for whatever instance a command would write, delete or place.
std::optional<Error> Hub::outdated(const World& world, const Command& command) const {
    const bool creating = command.method == "object.create";
    const auto named = Id::parse(command.params[creating ? "prefab" : "id"].asText());
    if (!named.ok()) return {};
    if (creating) return outdated(named.value());
    if (!world.has(named.value())) return {};

    const auto written = command.method == "object.delete" ? subtree(world, named.value()) : std::set<Id>{named.value()};
    for (auto object : written)
        if (const auto origin = world.origin(object))
            if (auto stale = outdated(origin->prefab)) return stale;

    return {};
}


void Hub::unapply(World& world, const std::vector<Applied>& done) {
    // An inverse of what just went in can't be refused, and value() throws if one ever is.
    for (auto step = done.rbegin(); step != done.rend(); ++step)
        for (const auto& inverse : step->inverse) commands.apply(world, inverse, ids).value();
}

void Hub::record(Id scene, const Command& command, const Applied& applied, const Json& took, const std::string& called) {
    append(command, scene, took, called);
    notices.wrote(applied.touched, command.maker, latest);
    for (auto object : applied.erased) notices.forget(object);
    for (auto object : applied.unfiled) notices.forget(object);
}

Result<Ok> Hub::unchanged(Id scene, Id object) {
    const auto name = place(scene, object);
    const auto text = project.text(project.file(scene, object).lexically_relative(project.root()));
    if (!text.ok() && text.error().code != "notFound") {
        auto error = text.error();
        error.path = name;
        return error;
    }

    const auto now = text.ok() ? std::optional(fnv(text.value())) : std::nullopt;
    const auto found = known.find(name);
    const File file = found == known.end() ? File{} : found->second;
    if (!file.broken && file.hash == now) return Ok{};
    return Error{"busy", "",
                 "The object's file was changed outside the hub. Try again. If status lists the file as a problem, fix it first.", "",
                 object.text()};
}

Result<Ok> Hub::store(Id scene, Id object) {
    const World& world = *scenes.at(scene).world;
    Result<Ok> stored = Ok{};
    std::optional<uint64_t> written;
    if (!world.has(object)) {
        stored = project.erase(scene, object);
    } else {
        auto record = take(world, object, migrations);
        if (!record.ok()) return record.error();
        stored = project.save(scene, record.value());
        written = fnv(writeObject(record.value()));
    }
    // What was wrong with the old file went with it. A shared ID is the other scene's file too, so it stays.
    if (stored.ok()) {
        File& noted = known[place(scene, object)];
        noted = {written, noted.stamp + 1, false};
        std::erase_if(faults, [&, file = place(scene, object)](const Problem& each) { return each.file == file && each.code != "taken"; });
    }
    return stored;
}

std::string Hub::place(Id scene, Id object) const {
    return platform::spell(project.file(scene, object).lexically_relative(project.root()).generic_wstring());
}

void Hub::append(const Command& command, Id scene, const Json& took, const std::string& called) {
    const auto since1970 = std::chrono::system_clock::now().time_since_epoch();
    const double at = std::chrono::duration<double>(since1970).count();
    log.push_back(std::make_shared<const Change>(Change{++latest, command.maker, command.method, called, command.params, scene, at, took}));
    if (log.size() > logLimit) log.pop_front();
    arrived.notify_all();
}

Result<Json> Hub::createScene(const Command& command) {
    if (!command.params["name"].isText()) return invalid("name", "text");
    const auto& name = command.params["name"].asText();
    // Checked as any writing command's is, though nothing can join a scene's making.
    if (auto step = stepped(command.params); !step.ok()) {
        return step.error();
    }
    auto id = project.addScene(name, migrations);
    if (!id.ok()) return id.error();

    scenes.emplace(id.value(), Opened{name, std::make_unique<World>(schema)});
    folders.push_back(id.value());
    const Command made{command.method, Json::Map{{"id", id.value().text()}, {"name", name}}, command.maker};
    append(made, id.value(), {}, title(made, nowhere));
    return Json(Json::Map{{"id", id.value().text()}, {"seq", latest}});
}

Result<Json> Hub::listScenes() const {
    Json::List listed;
    for (const auto& [id, scene] : scenes)
        listed.push_back(Json::Map{{"id", id.text()}, {"name", scene.name}, {"objects", scene.world->count()}});
    return Json(Json::Map{{"scenes", std::move(listed)}});
}

// The titles of what a maker would undo and redo next, each empty when there's none.
Result<Json> Hub::history(const std::string& maker) const {
    const auto* undo = stacks.next(maker, false);
    const auto* redo = stacks.next(maker, true);

    auto called = [](const Undo::Entry* entry) { return entry ? title(entry->wording, entry->about.size()) : std::string(); };

    return Json(Json::Map{{"undo", called(undo)}, {"redo", called(redo)}});
}


// The answer to scene.read, or its refusal, laid out from a copy of the scene. It needs no lock. The
// copy and whatever is built on the way are freed before the caller has to take one.
static Result<Json> laidOut(Id scene, const std::string& name, uint64_t seq, std::vector<Copy> copies, const Schema& schema,
                            const Migrations& migrations) {
    // Each object is laid out as its file would be, with its values and no prefab, as a reader has no
    // prefabs to look in.
    Json::Map objects;

    for (const auto& copy : copies) {
        auto record = plain(copy, schema, migrations);
        if (!record.ok()) {
            return record.error();
        }

        auto file = parse(writeObject(record.value()));
        if (!file.ok()) {
            return file.error();
        }

        file.value().erase("id");
        objects.emplace(copy.id.text(), std::move(file.value()));
    }

    // Measured inside a map under result, as it's sent, since indenting makes every line longer
    // there.
    Json reply;
    reply["result"] = Json::Map{{"id", scene.text()}, {"name", name}, {"seq", seq}, {"hash", hex(hash(copies))}};
    // Moved in afterwards, as a list of members like the one above would copy every object.
    reply["result"]["objects"] = std::move(objects);

    const size_t size = write(reply).size();
    if (size > textLimit - replyRoom) {
        return Error{"range", "scene", "The scene is too big to give in one answer. Split it into smaller scenes.",
                     "at most " + std::to_string(textLimit - replyRoom) + " bytes", std::to_string(size) + " bytes"};
    }

    return std::move(reply["result"]);
}


// A scene as the hub holds it, with the seq and the hash that's true at. It looks at no file. Writes
// go on while the answer is laid out, so all it says is from the moment the scene was copied.
Result<Json> Hub::readScene(const Command& command, std::unique_lock<std::mutex>& lock) {
    auto scene = named(command.params["scene"]);
    if (!scene.ok()) {
        return scene.error();
    }

    const Opened& opened = scenes.at(scene.value());
    const std::string name = opened.name; // an edit to scene.json can change it
    const uint64_t seq = latest;
    auto copies = opened.world->copy();

    lock.unlock();

    std::vector<Id> shown;
    shown.reserve(copies.size());
    for (const auto& copy : copies) {
        shown.push_back(copy.id);
    }

    auto answer = laidOut(scene.value(), name, seq, std::move(copies), schema, migrations);

    lock.lock();

    if (!answer.ok()) {
        return answer;
    }

    answer.value()["hub"] = self;

    // Every value has been shown, as of the copy. A write made since isn't in the answer, and a
    // refused read shows nothing.
    for (auto id : shown) {
        notices.saw(command.maker, id, seq);
    }

    return answer;
}

Result<Json> Hub::status() const {
    const auto names = notices.makers();
    return Json(Json::Map{{"seq", latest},
                          {"hub", self},
                          {"makers", Json::List(names.begin(), names.end())},
                          {"problems", listed(faults)},
                          {"memory", platform::memory()}});
}

// The four presence methods. What a result shows is as of now.
Result<Json> Hub::present(const Command& command) {
    const Json& params = command.params;
    const double now = platform::now();

    if (command.method == "presence.join") {
        const auto name = presence.join(command.maker, now);
        const auto sightings = presence.list(now);
        const auto joined = std::ranges::find(sightings, name, &Sighting::maker);

        return Json(Json::Map{{"maker", name}, {"slot", joined->slot}});
    }

    if (command.method == "presence.say") {
        auto text = readSaying(params["text"]);
        if (!text.ok()) {
            return text.error();
        }

        presence.say(command.maker, std::move(text.value()), now);
        return Json(Json::Map());
    }

    const bool telling = command.method == "presence.tell";

    if (telling) {
        auto placed = place(command, now);
        if (!placed.ok()) {
            return placed.error();
        }
    }

    auto sightings = presence.list(now);

    // Only the worlds know what has been deleted, before a selection was told or since.
    for (auto& sighting : sightings) {
        std::erase_if(sighting.selection, [&](Id object) { return !holding(object); });
    }

    if (telling) {
        std::erase_if(sightings, [&](const Sighting& each) { return each.maker == command.maker; });
    }

    return Json(Json::Map{{"makers", listed(sightings)}});
}

// Keeps where an editor says it is. All of it is read before any is kept, so that a refused tell
// changes nothing.
Result<Ok> Hub::place(const Command& command, double now) {
    const Json& params = command.params;
    Id scene;
    Json camera;
    std::vector<Id> selection;

    if (params.has("scene")) {
        auto wanted = named(params["scene"]);
        if (!wanted.ok()) {
            return wanted.error();
        }
        scene = wanted.value();
    }

    if (params.has("camera")) {
        auto read = readCamera(params["camera"]);
        if (!read.ok()) {
            return read.error();
        }
        camera = std::move(read.value());
    }

    if (params.has("selection")) {
        auto read = readSelection(params["selection"]);
        if (!read.ok()) {
            return read.error();
        }
        selection = std::move(read.value());
    }

    presence.tell(command.maker, scene, std::move(camera), std::move(selection), now);
    return Ok{};
}

// What was applied after since, as far as one answer holds. The maker is marked as having seen that
// much.
Result<Json> Hub::changes(const Command& command, std::unique_lock<std::mutex>& lock) {
    const Json& params = command.params;

    // Ahead of everything about since, which means nothing when it was another hub that counted it.
    // Neither want nor detail names this hub, or a caller would put the name in and ask from the
    // same seq again.
    if (params.has("hub")) {
        if (!params["hub"].isText()) {
            return invalid("hub", "text");
        }

        if (params["hub"].asText() != self) {
            return Error{"stale", "hub",
                         "That seq is from a hub that has since stopped, and this one counts from 0 again. Read the project again "
                         "and go on from the seq and hub it gives.",
                         "", params["hub"].asText()};
        }
    }

    if (!params["since"].isInt() || params["since"].asInt() < 0) {
        return invalid("since", "a seq, 0 or more");
    }
    if (params.has("wait") && !params["wait"].isInt()) {
        return invalid("wait", "milliseconds");
    }

    auto wait = params["wait"].asInt();
    if (wait < 0 || wait > waitLimit) {
        return Error{"range", "wait", "That's longer or shorter than a call can wait.", "0 to " + std::to_string(waitLimit),
                     std::to_string(wait)};
    }

    auto since = static_cast<uint64_t>(params["since"].asInt());
    auto stale = [&](const char* detail) { return Error{"stale", "since", detail, "", std::to_string(since)}; };
    const char* gone = "The log doesn't have every change since then. Read the project again and go on from the seq and hub it gives.";

    // A number from before the hub was restarted can be ahead of it.
    if (since > latest) {
        return stale(gone);
    }

    arrived.wait_for(lock, std::chrono::milliseconds(wait), [&] { return latest > since || released; });
    if (latest - since > log.size()) {
        return stale(gone);
    }

    // Only the pointers are copied under the lock. Laying out a long log would hold up every writer.
    const std::vector<std::shared_ptr<const Change>> found(log.end() - static_cast<ptrdiff_t>(latest - since), log.end());
    uint64_t seq = latest;

    lock.unlock();

    Json::List listed;
    size_t used = 0;

    for (const auto& change : found) {
        const Json scene = change->scene ? Json(change->scene.text()) : Json();
        Json entry = Json::Map{{"seq", change->seq},       {"maker", change->maker}, {"method", change->method}, {"title", change->title},
                               {"params", change->params}, {"scene", scene},         {"at", change->at}};
        if (!change->replaced.isNull()) {
            entry["replaced"] = change->replaced;
        }

        used += sentSize(entry);
        if (used > textLimit - replyRoom) {
            break;
        }

        listed.push_back(std::move(entry));
    }

    const bool more = listed.size() < found.size();
    const bool stuck = more && listed.empty();
    if (more && !stuck) {
        seq = found[listed.size() - 1]->seq;
    }

    lock.lock();

    // An empty list with more would have the caller ask from the same seq for ever.
    if (stuck) {
        return stale(
            "The first change after since is too big for any answer. Read the project again and go on from the seq and hub it gives.");
    }

    // Marked up to the last one listed. A write made meanwhile has a higher seq, so it stays unseen.
    notices.saw(command.maker, since, seq);

    Json answer = Json::Map{{"changes", std::move(listed)}, {"seq", seq}, {"hub", self}};
    if (more) {
        answer["more"] = true;
    }

    return answer;
}

Result<Id> Hub::named(const Json& scene) const {
    if (!scene.isText()) return invalid("scene", "a scene's ID or name");
    if (auto id = Id::parse(scene.asText()); id.ok() && scenes.contains(id.value())) return id.value();

    std::vector<Id> found;
    for (const auto& [id, opened] : scenes)
        if (opened.name == scene.asText()) found.push_back(id);
    if (found.empty()) return Error{"notFound", "scene", "No scene has that ID or name. scene.list gives them.", "", scene.asText()};
    // A git merge can leave two scenes with one name.
    if (found.size() > 1)
        return Error{"invalid", "scene", "More than one scene has that name. Use the scene's ID.", "a scene's ID", scene.asText()};
    return found.front();
}

Id Hub::holding(Id object) const {
    for (const auto& [id, scene] : scenes)
        if (scene.world->has(object)) return id;
    return {};
}

bool Hub::taken(Id object, Id besides) const {
    if (auto scene = holding(object); scene && scene != besides) return true;
    // A file that didn't load is in no world, and saving over it would destroy what somebody could still repair.
    return std::ranges::any_of(folders, [&](Id scene) { return occupied(project.file(scene, object)); });
}

// The file of whatever has an ID, for a refusal to name.
std::string Hub::owner(Id object) const {
    for (auto scene : folders)
        if (occupied(project.file(scene, object))) return place(scene, object);

    return place(holding(object), object);
}

Json listed(const std::vector<Problem>& problems) {
    Json::List found;
    for (const auto& problem : problems)
        found.push_back(Json::Map{
            {"file", problem.file}, {"line", problem.line}, {"code", problem.code}, {"path", problem.path}, {"detail", problem.detail}});
    return found;
}

} // namespace orrery
