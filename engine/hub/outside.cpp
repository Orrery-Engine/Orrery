// How the hub brings its world into line with files that changed outside it.
#include "hub/hub.h"

#include "command/title.h"

#include "core/hash.h"
#include "core/jobs.h"
#include "core/platform.h"
#include "project/links.h"

#include <chrono>
#include <system_error>
#include <thread>
#include <utility>

namespace orrery {

namespace disk = std::filesystem;

// Between rescan's two looks at a file. One whose bytes change in that time is still being written.
constexpr std::chrono::milliseconds stillness{50};

// What a path from the root is to the hub, with "object" as the kind of an object's file. Nothing for any other file, which
// takes in .orrery and .tmp files.
static std::optional<Project::Document> classify(const disk::path& path) {
    std::vector<std::string> parts;
    for (const auto& part : path) parts.push_back(platform::spell(part.generic_wstring()));
    if (parts.empty() || !parts.back().ends_with(".json")) return {};

    if (parts.size() == 1 && parts[0] == "project.json") return Project::Document{path, "project", {}};
    if (parts.size() == 2 && parts[0] == "settings") return Project::Document{path, "settings", {}};
    if (parts.size() == 2 && parts[0] == "prefabs") return Project::Document{path, "prefab", {}};
    if (parts.size() >= 2 && parts[0] == "models" && isModel(path.stem())) return Project::Document{path, "asset", {}};
    if (parts.size() < 3 || parts[0] != "scenes") return {};
    const auto scene = Id::parse(parts[1]);
    if (!scene.ok() || scene.value().kind() != Id::Kind::scene) return {};
    if (parts.size() == 3 && parts[2] == "scene.json") return Project::Document{path, "scene", scene.value()};
    if (parts.size() == 4 && parts[2] == "objects") return Project::Document{path, "object", scene.value()};
    return {};
}

// The path a Problem::file spells.
static disk::path unspell(const std::string& file) { return std::u8string(file.begin(), file.end()); }

// The commands that turn the object the world has into the one its file has.
static std::vector<Command> difference(const Record& was, const Record& now, const Schema& schema) {
    std::vector<Command> commands;
    const auto id = was.id.text();
    auto set = [&](const std::string& path, Json value) {
        commands.push_back({"object.set", Json::Map{{"id", id}, {"path", path}, {"value", std::move(value)}}, outsideMaker});
    };

    if (was.name != now.name) set("name", now.name);
    if (was.parent != now.parent) set("parent", now.parent ? Json(now.parent.text()) : Json());

    for (const auto& [name, values] : was.components)
        if (!now.components.contains(name)) commands.push_back({"object.remove", Json::Map{{"id", id}, {"component", name}}, outsideMaker});
    for (const auto& [name, values] : now.components) {
        const auto before = was.components.find(name);
        const bool added = before == was.components.end();
        if (added) commands.push_back({"object.add", Json::Map{{"id", id}, {"component", name}}, outsideMaker});

        // A record leaves out a field that has its default.
        for (const auto& field : schema.find(name)->fields) {
            const Json& value = values.has(field.name) ? values[field.name] : field.fallback;
            const Json& old = !added && before->second.has(field.name) ? before->second[field.name] : field.fallback;
            if (old != value) set(name + "." + field.name, value);
        }
    }
    return commands;
}


// The commands that turn an instance the world has into what its file says, when it's still from the same prefab. An override
// that has gone from the file goes back to what the prefab gives.
static Result<std::vector<Command>> overriding(const World& world, const Record& instance, const Prefab& prefab,
                                               const Migrations& migrations) {
    std::vector<Command> commands;

    for (const auto& [inner, object] : prefab.objects) {
        const bool root = inner == prefab.root;
        auto was = plain(world, root ? instance.id : derive(instance.id, inner), migrations);
        if (!was.ok()) return was.error();

        Record now = was.value();
        if (root) {
            now.name = instance.name;
            now.parent = instance.parent;
        }

        now.components = world.origin(now.id)->components;
        for (const auto& [name, values] : instance.overrides[inner.text()].asMap())
            for (const auto& [field, value] : values.asMap()) now.components[name][field] = value;

        const auto found = difference(was.value(), now, world.schema);
        commands.insert(commands.end(), found.begin(), found.end());
    }

    return commands;
}


void Hub::outside(const std::vector<disk::path>& changed) {
    std::lock_guard one(reconciling);
    std::vector<Project::Document> documents;
    std::set<disk::path> objects;
    for (const auto& each : changed) {
        auto file = classify((project.root() / each).lexically_relative(project.root()));
        if (!file) continue;
        if (file->kind == "object")
            objects.insert(file->file);
        else
            documents.push_back(std::move(*file));
    }
    reconcile(documents, std::move(objects), nullptr);
}

void Hub::rescan() {
    const auto contents = project.contents();
    auto documents = contents.documents;
    std::set<disk::path> objects;
    for (const auto& document : documents) {
        if (document.kind != "scene") continue;
        // A folder that can't be listed still has the files the hub knows of looked at.
        if (auto listed = project.objects(document.scene); listed.ok()) {
            objects.insert(listed.value().files.begin(), listed.value().files.end());
            // Looked at too, so that they're refused and listed.
            for (const auto& link : listed.value().links) {
                objects.insert(unspell(link.path));
            }
        }
    }
    {
        std::lock_guard lock(guard);
        for (const auto& [name, file] : known)
            if (auto found = classify(unspell(name)); found && found->kind == "object") objects.insert(found->file);
        // contents names only the folders that are there, and a scene's can have been moved away.
        for (const auto& [id, scene] : scenes) documents.push_back({Project::sceneFile(id), "scene", id});
        // Nor does it name a prefab's file that has gone.
        for (const auto& [id, prefab] : prefabs) documents.push_back({Project::prefabFile(id), "prefab", {}});
    }

    Hashes first;
    for (const auto& path : objects) {
        const auto name = platform::spell(path.generic_wstring());
        if (auto text = project.text(path); text.ok())
            first[name] = fnv(text.value());
        else if (text.error().code == "notFound")
            first[name] = std::nullopt;
    }
    std::this_thread::sleep_for(stillness);
    // Taken only now, so that outside isn't kept waiting through the pause.
    std::lock_guard one(reconciling);
    reconcile(documents, std::move(objects), &first);

    // A linked folder, or a link where the hub reads nothing, has no file of its own to look at again.
    // What's listed for those is made afresh from what's there now. Every one of them is invalid.
    auto places = contents.links;
    places.insert(places.end(), contents.faults.begin(), contents.faults.end());
    auto placed = [](const Problem& each) { return each.code == "invalid" && !classify(unspell(each.file)); };

    std::lock_guard lock(guard);
    std::erase_if(faults, placed);
    for (const auto& place : places) {
        if (auto found = folderProblem(place); placed(found)) {
            faults.push_back(std::move(found));
        }
    }
}

void Hub::reconcile(const std::vector<Project::Document>& documents, std::set<disk::path> pending, const Hashes* first) {
    // Every file in problems is looked at again, as what was wrong can have been put right by another file.
    auto revisit = [&] {
        for (const auto& fault : faults)
            if (auto found = classify(unspell(fault.file)); found && found->kind == "object") pending.insert(found->file);
    };
    {
        std::lock_guard lock(guard);
        // Before the objects, which may be in a scene that one of these brings.
        for (const auto& document : documents) {
            review(document);
            if (document.kind != "scene") continue;
            // Files that went while scene.json was missing were passed over then, and nobody will report them again.
            for (const auto& [name, file] : known)
                if (auto found = classify(unspell(name)); found && found->kind == "object" && found->scene == document.scene)
                    pending.insert(found->file);
        }
        revisit();
    }

    // A round that changes nothing is the last, as the next would find the same.
    for (bool again = true; again && !pending.empty();) {
        const std::vector<disk::path> batch(pending.begin(), pending.end());
        std::vector<unsigned> stamps;
        {
            std::lock_guard lock(guard);
            for (const auto& path : batch) stamps.push_back(known[platform::spell(path.generic_wstring())].stamp);
        }
        // Without the lock, so that makers aren't held up by the reading.
        std::vector<Entry> entries(batch.size());
        // text and not object, as nobody has asked about links in a path the watcher gave.
        each(batch.size(),
             [&](size_t index) { entries[index] = checkObject(batch[index], project.text(batch[index]), schema, migrations); });

        std::lock_guard lock(guard);
        pending.clear();
        again = false;
        std::vector<Record> records;
        std::multimap<Id, size_t> sources; // places in entries, by the ID of the record that came from each
        std::vector<size_t> gone;
        for (size_t index = 0; index < entries.size(); index++) {
            auto& entry = entries[index];
            // Under the lock, as a prefab can have been added since the file was read.
            fit(project, entry, prefabs, schema);
            const File& file = known[entry.file];
            // The hub has written it since the stamps were taken, so what was read may be older than the world.
            if (file.stamp != stamps[index]) {
                pending.insert(batch[index]);
                again = true;
                continue;
            }
            if (!entry.gone && !entry.reading) {
                refuse(entry.file, entry.problems);
                continue;
            }
            const auto now = entry.reading ? std::optional(entry.hash) : std::nullopt;
            if (first) {
                const auto before = first->find(entry.file);
                if (before != first->end() && before->second != now) continue;
            }
            if (!file.broken && file.hash == now) continue;

            if (entry.gone) {
                gone.push_back(index);
            } else if (!entry.reading->faults.empty() || !entry.placeable) {
                auto found = entry.problems;
                if (!entry.canonical) found.push_back({entry.file, 0, "invalid", "", "not canonical"});
                refuse(entry.file, std::move(found));
            } else if (const Id id = entry.reading->record.id; id != entry.name) {
                refuse(entry.file, {{entry.file, 0, "invalid", "id",
                                     "The file's name and the ID inside it, " + id.text() + ", differ. Make them match."}});
            } else {
                records.push_back(entry.reading->record);
                sources.emplace(id, index);
            }
        }

        // Parents go in before their children, and deletes come last, so that a child moved out from under one survives it.
        for (const auto& record : ordered(std::move(records))) {
            const auto source = sources.find(record.id);
            const auto index = source->second;
            sources.erase(source);
            if (accept(batch[index], entries[index], pending)) again = true;
        }
        for (auto index : gone)
            if (drop(batch[index], entries[index], pending)) again = true;
        revisit();
    }
}

// Adds and logs a prefab the hub hasn't got. One it has stays as it was, and its file is listed while it says otherwise.
void Hub::reviewPrefab(const disk::path& path) {
    const auto file = platform::spell(path.generic_wstring());
    const auto id = Id::parse(platform::spell(path.stem()));
    const auto held = id.ok() ? prefabs.find(id.value()) : prefabs.end();

    std::error_code failed;
    const bool present = disk::status(project.root() / path, failed).type() != disk::file_type::not_found;
    std::vector<Problem> found;
    if (present) checkPrefab(project, path, schema, migrations, found);

    if (held == prefabs.end()) {
        if (present && id.ok())
            if (auto read = project.prefab(id.value(), schema, migrations); read.ok()) {
                Json params = Json::Map{{"id", id.value().text()}, {"name", read.value().name}};
                prefabs.emplace(id.value(), std::move(read.value()));

                // A stopgap until changed prefabs bring a command, so don't copy it: changes go through Commands::apply.
                const Command made{"prefab.create", std::move(params), outsideMaker};
                append(made, {}, {}, title(made, nowhere));
            }
    } else {
        // Laid out by us, so that a change of layout and the hub's own write are no change.
        const auto read = project.prefab(id.value(), schema, migrations);
        if (!read.ok() || writePrefab(read.value()) != writePrefab(held->second))
            found = {{file, 0, "stale", "", file + " has changed or gone since the hub read it. Start the hub again to take it in."}};
    }

    list(file, std::move(found));
}

void Hub::review(const Project::Document& document) {
    std::error_code failed;
    if (document.kind == "prefab") return reviewPrefab(document.file);

    const auto full = project.root() / document.file;
    const bool present = disk::is_regular_file(full, failed), scened = document.kind == "scene";

    if (scened && present) {
        for (const auto& scene : project.scenes(migrations)) {
            if (scene.id != document.scene) continue;
            if (auto opened = scenes.find(scene.id); opened != scenes.end()) {
                opened->second.name = scene.name;
                continue;
            }
            scenes.emplace(scene.id, Opened{scene.name, std::make_unique<World>(schema)});
            folders.push_back(scene.id);
            const Command made{"scene.create", Json::Map{{"id", scene.id.text()}, {"name", scene.name}}, outsideMaker};
            append(made, scene.id, {}, title(made, nowhere));
        }
    }

    // What validate would look at: a settings file that's there, and a scene.json whose folder is.
    std::vector<Problem> found;
    if (present || document.kind == "project" ||
        (scened && (scenes.contains(document.scene) || disk::is_directory(full.parent_path(), failed))))
        checkDocument(project, document, migrations, found);
    list(platform::spell(document.file.generic_wstring()), std::move(found));
}

bool Hub::accept(const disk::path& path, const Entry& entry, std::set<disk::path>& again) {
    const Record& record = entry.reading->record;
    const Id scene = classify(path)->scene;
    bool moved = false;
    auto refused = [&](const Error& fault) {
        refuse(entry.file, {{entry.file, 0, fault.code, fault.path, fault.detail}});
        return moved;
    };

    if (!scenes.contains(scene)) return refused({"notFound", "", "There's no scene.json for this scene, so it isn't listed.", "", ""});

    const Id holder = holding(record.id);
    const Origin* origin = holder ? scenes.at(holder).world->origin(record.id) : nullptr;
    // An instance's inner object has no file of its own, so no file can say what it is.
    if (origin && origin->instance != record.id)
        return refused(
            {"taken", "id",
             "The instance in " + place(holder, origin->instance) + " gives one of its objects this ID. Give one of them a new ID.", "",
             ""});

    // Empty for an object that isn't an instance, or that the hub hasn't got.
    const Id was = origin ? origin->prefab : Id{};
    // The file may be written for what the prefab's file says now.
    for (auto prefab : {was, record.prefab})
        if (auto stale = outdated(prefab)) return refused(*stale);

    if (holder && holder != scene) {
        std::error_code failed;
        if (disk::status(project.file(holder, record.id), failed).type() != disk::file_type::not_found)
            return refused(
                {"taken", "id", place(holder, record.id) + " in another scene has this ID too. Give one of them a new ID.", "", ""});
        // Its file has gone from there, so it has moved here.
        auto left = adopt(holder, {{"object.delete", Json::Map{{"id", record.id.text()}}, outsideMaker}}, again);
        if (!left.ok()) return refused(left.error());
        moved = true;
    }

    const bool held = holding(record.id) == scene;
    // Whether the object stays what it is, plain or from one prefab. Otherwise it's deleted and made again.
    const bool same = held && was == record.prefab;

    // The inner objects of a new instance take IDs, which no file or other scene may have.
    if (!same)
        for (auto each : entry.derived)
            if (taken(each, scene))
                return refused({"taken", "id",
                                "Its prefab gives it an object with the ID " + each.text() + ", which " + owner(each) +
                                    " has. Give one of them a new ID.",
                                "", ""});

    std::vector<Command> wanted;
    if (same && record.prefab) {
        auto found = overriding(*scenes.at(scene).world, record, prefabs.at(record.prefab), migrations);
        if (!found.ok()) return refused(found.error());
        wanted = std::move(found.value());
    } else if (same) {
        auto before = take(*scenes.at(scene).world, record.id, migrations);
        if (!before.ok()) return refused(before.error());
        wanted = difference(before.value(), record, schema);
    } else {
        if (held) wanted.push_back({"object.delete", Json::Map{{"id", record.id.text()}}, outsideMaker});

        wanted.push_back(recreate(record));
        if (record.prefab) {
            const auto sets = restoring(record, prefabs.at(record.prefab).root);
            wanted.insert(wanted.end(), sets.begin(), sets.end());
        }
        for (auto& command : wanted) command.maker = outsideMaker;
    }

    // All in one, so that an object which is made again is never left deleted.
    auto done = adopt(scene, wanted, again);
    if (!done.ok()) return refused(done.error());

    File& file = known[entry.file];
    file.hash = entry.hash;
    file.broken = false;
    auto found = entry.problems; // an override that repeats the prefab, which is layout
    if (!entry.canonical) found.push_back({entry.file, 0, "invalid", "", "not canonical"});
    list(entry.file, std::move(found));
    return true;
}

bool Hub::drop(const disk::path& path, const Entry& entry, std::set<disk::path>& again) {
    const Id scene = classify(path)->scene;
    // A file named by an inner object's ID was never that object's, so there's nothing to delete with it.
    const bool here = entry.name && holding(entry.name) == scene && !scenes.at(scene).world->inner(entry.name);
    if (here) {
        std::error_code failed;
        // A whole folder out of reach looks the same as every file in it deleted, so nothing goes without its scene.json.
        // is_regular_file follows a link, and a linked scene.json is no scene.json.
        const auto sceneFile = Project::sceneFile(scene);
        if (!unlinked(project.root(), sceneFile).ok() || !disk::is_regular_file(project.root() / sceneFile, failed)) {
            review({Project::sceneFile(scene), "scene", scene});
            return false;
        }
        // Some editors delete a file and write it anew.
        if (disk::status(project.root() / path, failed).type() != disk::file_type::not_found) {
            again.insert(path);
            return true;
        }
        if (const auto origin = scenes.at(scene).world->origin(entry.name))
            if (auto stale = outdated(origin->prefab)) {
                refuse(entry.file, {{entry.file, 0, stale->code, "", stale->detail}});
                return false;
            }
        if (!adopt(scene, {{"object.delete", Json::Map{{"id", entry.name.text()}}, outsideMaker}}, again).ok()) return false;
    }

    File& file = known[entry.file];
    file.hash.reset();
    file.broken = false;
    list(entry.file, {});
    return here;
}

Result<std::vector<Applied>> Hub::apply(World& world, const std::vector<Command>& wanted) {
    std::vector<Applied> done;
    for (const auto& command : wanted) {
        auto step = commands.apply(world, command, ids);
        if (!step.ok()) {
            unapply(world, done);
            return step.error();
        }
        done.push_back(std::move(step.value()));
    }
    return done;
}

Result<Ok> Hub::adopt(Id scene, const std::vector<Command>& wanted, std::set<disk::path>& again) {
    World& world = *scenes.at(scene).world;
    // Tried as one, so that a file goes in whole or not at all. Then one at a time, as each command has its own losers.
    auto tried = apply(world, wanted);
    if (!tried.ok()) return tried.error();
    unapply(world, tried.value());

    for (const auto& command : wanted) {
        const auto lost = losses(world, command);
        const auto called = title(command, world);
        const auto done = apply(world, {command}).value();
        const Applied& applied = done.front();
        record(scene, command, applied, replaced(lost), called);
        // No commands to run, as outside never undoes. What it touched is how another maker's undo finds it in the way.
        stacks.did(command.maker, {scene, latest, {}, applied.touched, {}});
        tell(scene, lost, command.maker);

        // A delete takes what's under the object out of the world, and those files can still be there.
        for (auto object : applied.erased) {
            const auto name = place(scene, object);
            std::error_code failed;
            const bool there = disk::status(project.file(scene, object), failed).type() != disk::file_type::not_found;
            File& file = known[name];
            file.hash.reset();
            file.broken = there;
            if (there)
                again.insert(unspell(name));
            else
                list(name, {});
        }
    }
    return Ok{};
}

void Hub::refuse(const std::string& file, std::vector<Problem> found) {
    known[file].broken = true;
    list(file, std::move(found));
}

void Hub::list(const std::string& file, std::vector<Problem> found) {
    // A linked folder is listed under its own path, by whichever file under it met the link, so that
    // path is replaced too.
    std::erase_if(faults, [&](const Problem& each) {
        return each.file == file || std::ranges::find(found, each.file, &Problem::file) != found.end();
    });
    faults.insert(faults.end(), found.begin(), found.end());
}

} // namespace orrery
