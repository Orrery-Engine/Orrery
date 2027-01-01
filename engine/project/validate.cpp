#include "project/validate.h"

#include "core/hash.h"
#include "core/jobs.h"
#include "core/platform.h"
#include "project/reread.h"
#include "project/settings.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace orrery {

// A fault as a problem in a file. parse puts the line at the front of detail, and it's taken off there to be held once.
static Problem problem(std::string file, const Error& fault) {
    Problem found{std::move(file), 0, fault.code, fault.path, fault.detail};
    if (found.detail.starts_with("line ")) {
        std::from_chars(found.detail.data() + 5, found.detail.data() + found.detail.size(), found.line);
        found.detail.erase(0, found.detail.find(": ") + 2);
    }
    if (!fault.want.empty()) found.detail += " Expected " + fault.want + ".";
    if (!fault.got.empty()) found.detail += " Got " + fault.got + ".";
    return found;
}

Problem folderProblem(Error fault) {
    auto folder = std::exchange(fault.path, "");
    return problem(std::move(folder), fault);
}

// A refusal to hand over a file or a folder. Project gives invalid only for a link, and its path is
// the link, which is then the file at fault.
static Problem refused(std::string file, const Error& fault) {
    return fault.code == "invalid" ? folderProblem(fault) : problem(std::move(file), fault);
}

static Problem notCanonical(const std::string& file) { return {file, 0, "invalid", "", "not canonical"}; }

Entry checkObject(const std::filesystem::path& path, const Result<std::string>& text, const Schema& schema, const Migrations& migrations) {
    Entry object;
    object.file = platform::spell(path.generic_wstring());
    auto name = Id::parse(platform::spell(path.stem()));
    if (name.ok() && name.value().kind() == Id::Kind::object) object.name = name.value();

    if (!text.ok()) {
        // Erased since the folder was listed. For a scene's object, reread has looked again first.
        object.gone = text.error().code == "notFound";
        if (!object.gone) object.problems.push_back(problem(object.file, text.error()));
        return object;
    }
    object.reading = examine(text.value(), schema, migrations);
    object.hash = fnv(text.value());
    for (const auto& fault : object.reading->faults) object.problems.push_back(problem(object.file, fault));

    // An old file stays old until something writes it, so it's held against its own data laid out our way. So is one with
    // faults, which writeObject can't give back whole.
    if (const auto held = parse(text.value()); held.ok()) {
        const Json& file = held.value();
        bool current = file.isMap() && file["v"] == Json(migrations.latest("object"));
        object.canonical = text.value() == (current && object.reading->faults.empty() ? writeObject(object.reading->record) : write(file));
    }
    return object;
}

// Holds an instance to its prefab, adding what's wrong to object and noting what its inner objects take.
void fit(const Project& project, Entry& object, const Prefabs& prefabs, const Schema& schema) {
    if (!object.reading || !object.reading->record.prefab) return;
    const Record& record = object.reading->record;
    auto report = [&](const char* code, const std::string& path, std::string detail) {
        object.problems.push_back({object.file, 0, code, path, std::move(detail)});
    };

    auto found = prefabs.find(record.prefab);
    if (found == prefabs.end()) {
        object.placeable = false;
        std::error_code failed;
        if (std::filesystem::exists(project.root() / Project::prefabFile(record.prefab), failed))
            report("invalid", "prefab", "The file of its prefab, " + record.prefab.text() + ", is broken. Fix that file first.");
        else
            report("notFound", "prefab",
                   "No prefab has the ID " + record.prefab.text() + ". Bring its file back, change prefab or delete this object.");
        return;
    }
    const Prefab& prefab = found->second;
    std::map<Id, Id> parents;
    for (const auto& [inner, each] : prefab.objects) parents.emplace(inner, each.parent);
    if (record.id) object.derived = derived(prefab, record.id);
    for (const auto& [inner, level] : levels(parents).level) object.height = std::max(object.height, level);

    // A file with faults of its own isn't held to more.
    if (!object.reading->faults.empty()) return;
    for (const auto& fault : unplaceable(prefab, record)) {
        object.placeable = false;
        report(fault.code.c_str(), fault.path, fault.detail);
    }
    if (object.placeable && record.id)
        for (const auto& path : repeated(prefab, record, schema))
            report("invalid", path, "That's the prefab's own value, so the next save takes this override out.");
}

// One value in the project that points at a model: its file, its path in the file and the ID.
struct Use {
    std::string file, path;
    Id model;
};


// The places in an object that point at a model, in its components and in its overrides. The schema
// says which fields those are. before is what a path in this object starts with.
static std::vector<Use> pointing(const Record& record, const std::string& file, const std::string& before, const Schema& schema) {
    std::vector<Use> found;
    auto search = [&](const std::map<std::string, Json>& components, const std::string& start) {
        for (const auto& [name, values] : components) {
            const Component* component = schema.find(name);
            if (!component) {
                continue;
            }

            for (const auto& field : component->fields) {
                if (field.kind != Field::Kind::ref || field.target != Id::Kind::asset) {
                    continue;
                }
                // A field with nothing chosen doesn't parse, and is fine.
                if (auto id = Id::parse(values[field.name].asText()); id.ok()) {
                    found.push_back({file, start + name + "." + field.name, id.value()});
                }
            }
        }
    };

    search(record.components, before);
    for (const auto& [inner, components] : record.overrides.asMap()) {
        search(components.asMap(), before + "overrides." + inner + ".");
    }

    return found;
}


// What's wrong inside a model's small file, and whether its model is still beside it.
static std::vector<Problem> checkAsset(const Project& project, const std::filesystem::path& path, const Json& held) {
    auto file = platform::spell(path.generic_wstring());
    std::vector<Problem> found;

    if (!held.has("id")) {
        found.push_back({file, 0, "invalid", "id", "The file has no id. Add it."});
    } else if (!held["id"].isText()) {
        found.push_back(problem(file, {"mismatch", "id", "That isn't the kind of value that goes here.", "text", ""}));
    } else if (auto id = Id::parse(held["id"].asText()); !id.ok() || id.value().kind() != Id::Kind::asset) {
        Error other{"invalid", "id", "That isn't a model's ID.", "an asset ID, which starts a_", held["id"].asText()};
        found.push_back(problem(file, other));
    }

    auto model = path;
    model.replace_extension();
    std::error_code failed;
    if (!std::filesystem::is_regular_file(project.root() / model, failed)) {
        auto gone = "The model " + platform::spell(model.generic_wstring()) + " has gone. Bring it back or delete this file.";
        found.push_back({file, 0, "notFound", "", gone});
    }

    return found;
}


// What's wrong between the models and what points at them: an ID that two carry, and a use of an ID
// that doesn't lead to one model with its source.
static std::vector<Problem> checkModels(const Project& project, const std::vector<Asset>& models, const std::vector<Use>& uses) {
    std::vector<Problem> found;
    auto spelled = [](const Asset& model) { return platform::spell(model.file.generic_wstring()); };

    // models is by ID, so the ones that share one are side by side.
    for (const auto& model : models) {
        auto shared = std::ranges::equal_range(models, model.id, {}, &Asset::id);
        if (shared.size() < 2) {
            continue;
        }

        const Asset& other = shared.front().file == model.file ? shared[1] : shared.front();
        auto detail = spelled(other) + ".json has the ID " + model.id.text() +
                      " too. Delete the copy's small file and add the copy again, which gives it an ID of its own.";
        found.push_back({spelled(model) + ".json", 0, "taken", "id", detail});
    }

    for (const auto& use : uses) {
        auto carrying = std::ranges::equal_range(models, use.model, {}, &Asset::id);
        std::error_code failed;

        if (carrying.empty()) {
            auto detail = "No model has the ID " + use.model.text() +
                          ". Its small file may be gone or broken. Bring it back or fix it, or pick another model.";
            found.push_back({use.file, 0, "notFound", use.path, detail});
        } else if (carrying.size() > 1) {
            // "a and b", or "a, b and c".
            std::string names;
            for (size_t index = 0; index < carrying.size(); index++) {
                if (index > 0) {
                    names += index + 1 == carrying.size() ? " and " : ", ";
                }
                names += spelled(carrying[index]);
            }

            auto together = carrying.size() == 2 ? " both" : " all";
            auto detail = names + together + " have the ID " + use.model.text() + ". Choose which keeps it, and give the others new ones.";
            found.push_back({use.file, 0, "taken", use.path, detail});
        } else if (!std::filesystem::is_regular_file(project.root() / carrying.front().file, failed)) {
            auto detail = "The model " + spelled(carrying.front()) + " has gone. Bring it back or pick another model.";
            found.push_back({use.file, 0, "notFound", use.path, detail});
        }
    }

    return found;
}


// A scene's object files, the ID each one claims and the models they point at.
struct Scan {
    Loaded loaded;
    std::vector<std::pair<Id, std::string>> claims;
    std::vector<Use> uses;
};

// The objects of a scene that a stopped prefab.create didn't get round to erasing, each with what
// its file is told. The command gives the instance the top object's ID. One under any other ID was
// placed later, and the objects the prefab was made of are then the level's own.
static std::map<Id, std::string> leftovers(const std::vector<Entry>& objects, const Prefabs& prefabs) {
    std::map<Id, std::string> found;

    for (const auto& object : objects) {
        if (!object.reading || !object.reading->faults.empty()) {
            continue;
        }

        const Record& instance = object.reading->record;
        const auto prefab = prefabs.find(instance.prefab);
        if (instance.id != object.name || prefab == prefabs.end() || prefab->second.root != instance.id) {
            continue;
        }

        const auto detail = "The prefab " + instance.prefab.text() + " already makes this object, as part of " + instance.id.text() +
                            ", so this is a second copy. A prefab.create that was stopped partway "
                            "leaves these, and so can a merge. Delete this file. If somebody has "
                            "changed it since, make the same change to the instance first.";

        for (const auto& [inner, each] : prefab->second.objects) {
            if (inner != instance.id) {
                found.emplace(inner, detail);
            }
        }
    }

    return found;
}


static Scan scan(const Project& project, Id scene, const Schema& schema, const Migrations& migrations, const Prefabs& prefabs) {
    Scan found;
    auto& problems = found.loaded.problems;
    // The listing has asked about links, so object reads without asking again.
    auto listed = reread([&] { return project.objects(scene); }, [&](const std::filesystem::path& file) { return project.object(file); });
    if (!listed.ok()) {
        problems.push_back(folderProblem(listed.error()));
        return found;
    }

    const auto& files = listed.value().files;
    std::vector<Entry> objects(files.size());
    each(files.size(), [&](size_t index) { objects[index] = checkObject(files[index].file, files[index].text, schema, migrations); });
    std::erase_if(objects, [](const Entry& object) { return object.gone; });
    for (auto& object : objects) fit(project, object, prefabs, schema);

    // Which file stands for each ID: the one named by it, or else the first that claims it. names has the IDs of files that
    // claim something else, so that a parent whose file holds the wrong ID is still counted as there.
    std::map<Id, size_t> holder;
    std::map<Id, std::vector<size_t>> claimants;
    std::set<Id> names;
    // A linked file isn't read, and by its name the object still counts as there.
    for (const auto& link : listed.value().links) {
        problems.push_back(folderProblem(link));

        // Only .json files are listed, so the name is what's between the last slash and that.
        std::string_view name = link.path;
        name.remove_prefix(name.rfind('/') + 1);
        name.remove_suffix(std::string_view(".json").size());
        if (auto id = Id::parse(name); id.ok()) names.insert(id.value());
    }
    for (size_t index = 0; index < objects.size(); index++) {
        const auto& object = objects[index];
        if (object.name) names.insert(object.name);
        auto claim = object.claim();
        if (!claim) continue;
        claimants[claim].push_back(index);
        if (claim == object.name)
            holder.insert_or_assign(claim, index);
        else
            holder.try_emplace(claim, index);
        found.claims.emplace_back(claim, object.file);
    }

    // The IDs instances give their inner objects, which have no files.
    std::set<Id> inner;
    for (const auto& object : objects) inner.insert(object.derived.begin(), object.derived.end());
    // The first of an instance's that a file has too, or empty.
    auto met = [&](const Entry& object) {
        auto both = std::ranges::find_if(object.derived, [&](Id id) { return holder.contains(id) || names.contains(id); });
        return both == object.derived.end() ? Id{} : *both;
    };

    std::map<Id, Id> parents;
    for (const auto& [id, index] : holder) parents.emplace(id, objects[index].parent());
    const auto [level, looped] = levels(parents);

    // The ones a world can take, a level at a time so that each one's parent is settled before it.
    std::vector<std::pair<int, Id>> rows;
    for (const auto& [id, row] : level)
        if (row) rows.emplace_back(row, id);
    std::ranges::sort(rows);
    std::set<Id> kept;
    for (const auto& [row, id] : rows) {
        const auto& object = objects[holder.at(id)];
        auto parent = object.parent();
        bool sound = object.reading && object.reading->faults.empty() && object.name == id && object.placeable && !met(object);
        bool fits = row + object.height - 1 <= depthLimit;
        if (sound && fits && (!parent || kept.contains(parent))) kept.insert(id);
    }

    const auto copies = leftovers(objects, prefabs);

    for (size_t index = 0; index < objects.size(); index++) {
        auto& object = objects[index];
        auto claim = object.claim();
        auto parent = object.parent();
        auto report = [&](const char* code, const char* path, std::string detail) {
            object.problems.push_back({object.file, 0, code, path, std::move(detail)});
        };

        if (object.reading) {
            auto uses = pointing(object.reading->record, object.file, "", schema);
            found.uses.insert(found.uses.end(), uses.begin(), uses.end());
        }

        auto id = object.reading ? object.reading->record.id : Id{};
        if (id && id != object.name) {
            report("invalid", "id", "The file's name and the ID inside it, " + id.text() + ", differ. Make them match.");
            if (const auto& all = claimants.at(id); all.size() > 1) {
                // The rightly named file if there is one, or else the first other.
                auto other = holder.at(id) != index ? holder.at(id) : all[1];
                report("taken", "id", objects[other].file + " has this ID too. Give one of them a new ID.");
            }
        }

        if (auto both = met(object)) {
            auto other = holder.contains(both) ? objects[holder.at(both)].file : both.text() + ".json";
            report("taken", "id",
                   "Its prefab gives it an object with the ID " + both.text() + ", which " + other + " has. Give one of them a new ID.");
        }

        // A file whose name and ID differ may be somebody's new object, so it's never one to delete.
        const auto copy = claim == object.name ? copies.find(claim) : copies.end();

        // A leftover's parent may already be erased, and changing parent wouldn't help.
        if (copy != copies.end()) {
            report("invalid", "", copy->second);
        } else if (parent) {
            if (!holder.contains(parent) && inner.contains(parent))
                report("invalid", "parent",
                       "The object " + parent.text() +
                           " is part of a prefab's instance, and only its prefab puts objects under it. Change parent to the instance.");
            else if (!holder.contains(parent) && !names.contains(parent))
                report("notFound", "parent",
                       "No object in this scene has the ID " + parent.text() + ". It may have been deleted. Change parent or take it out.");
            else if (looped.contains(claim) && holder.at(claim) == index)
                report("cycle", "parent", "Following parent from this object leads back to it. Take parent out of one in the loop.");
            else if (level.contains(parent) && level.at(parent) + object.height > depthLimit)
                report("range", "parent", "Objects can only sit " + std::to_string(depthLimit) + " levels deep. Put this one higher up.");
            else if (!kept.contains(parent))
                report("invalid", "parent",
                       "Its parent " + parent.text() + " is there but was left out. The parent's own file has to be fixed first.");
        }

        if (!object.canonical) object.problems.push_back(notCanonical(object.file));
        problems.insert(problems.end(), object.problems.begin(), object.problems.end());

        if (kept.contains(claim) && holder.at(claim) == index) {
            // The hub finds a scene from an ID alone, so another scene's file mustn't have these either.
            for (auto derived : object.derived) found.claims.emplace_back(derived, object.file);
            found.loaded.hashes[claim] = object.hash;
            found.loaded.records.push_back(std::move(object.reading->record));
        }
    }
    std::ranges::sort(found.loaded.records, {}, &Record::id);
    return found;
}

// What's wrong with a prefab's file.
void checkPrefab(const Project& project, const std::filesystem::path& path, const Schema& schema, const Migrations& migrations,
                 std::vector<Problem>& problems) {
    auto file = platform::spell(path.generic_wstring());
    auto text = project.text(path);
    if (!text.ok()) {
        problems.push_back(refused(file, text.error()));
        return;
    }
    auto reading = examinePrefab(text.value(), schema, migrations);
    for (const auto& fault : reading.faults) problems.push_back(problem(file, fault));
    if (auto id = reading.prefab.id; id && id.text() != platform::spell(path.stem()))
        problems.push_back({file, 0, "invalid", "id", "The file's name and the ID inside it, " + id.text() + ", differ. Make them match."});

    // Held against its own data laid out our way, as an object's file is.
    if (const auto held = parse(text.value()); held.ok()) {
        const Json& given = held.value();
        bool current = given.isMap() && given["v"] == Json(migrations.latest("prefab"));
        if (text.value() != (current && reading.faults.empty() ? writePrefab(reading.prefab) : write(given)))
            problems.push_back(notCanonical(file));
    }
}

// What's wrong with project.json, a scene.json or a settings file.
void checkDocument(const Project& project, const Project::Document& document, const Migrations& migrations,
                   std::vector<Problem>& problems) {
    auto file = platform::spell(document.file.generic_wstring());
    auto report = [&](const char* code, const std::string& path, std::string detail) {
        problems.push_back({file, 0, code, path, std::move(detail)});
    };

    auto text = project.text(document.file);
    if (!text.ok()) {
        if (document.kind == "scene" && text.error().code == "notFound")
            report("notFound", "",
                   "The scene's folder has no scene.json, so nothing shows what's in it. Bring the file back or delete the folder.");
        else
            problems.push_back(refused(file, text.error()));
        return;
    }
    auto parsed = parse(text.value());
    if (!parsed.ok()) {
        problems.push_back(problem(file, parsed.error()));
        return;
    }

    Json lifted = parsed.value();
    auto current = migrations.lift(document.kind, lifted);
    const Json& held = lifted;
    if (!current.ok()) {
        problems.push_back(problem(file, current.error()));
    } else if (document.kind == "asset") {
        auto found = checkAsset(project, document.file, held);
        problems.insert(problems.end(), found.begin(), found.end());
    } else if (document.kind == "settings") {
        const auto known = fields(platform::spell(document.file.stem()));
        // A topic the engine doesn't know has no fields to hold its keys against.
        if (!known.empty()) {
            for (const auto& [key, value] : held.asMap()) {
                if (key == "v") continue;
                auto field = std::ranges::find(known, key, &Field::name);
                if (field == known.end())
                    report("unknown", key, "There's no setting by that name. Check the spelling, or take it out.");
                else if (auto taken = check(*field, value); !taken.ok())
                    problems.push_back(problem(file, taken.error()));
            }
        }
    } else {
        for (std::string key : {"id", "name"}) {
            if (key == "id" && document.kind != "scene") continue;
            if (!held.has(key))
                report("invalid", key, "The file has no " + key + ". Add it.");
            else if (!held[key].isText())
                problems.push_back(problem(file, {"mismatch", key, "That isn't the kind of value that goes here.", "text", ""}));
            else if (key == "id" && held[key].asText() != document.scene.text())
                report("invalid", key, "The ID has to be the folder's name, " + document.scene.text() + ".");
        }
    }

    if (text.value() != write(parsed.value())) problems.push_back(notCanonical(file));
}

Prefabs readPrefabs(const Project& project, const Schema& schema, const Migrations& migrations) {
    Prefabs sound;
    for (auto id : project.prefabs())
        if (auto prefab = project.prefab(id, schema, migrations); prefab.ok()) sound.emplace(id, std::move(prefab.value()));
    return sound;
}

Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations) {
    return gather(project, scene, schema, migrations, readPrefabs(project, schema, migrations));
}

Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations, const Prefabs& prefabs) {
    auto found = scan(project, scene, schema, migrations, prefabs).loaded;

    // Only whether it's there and opens. validate checks what's in it.
    auto file = Project::sceneFile(scene);
    if (auto text = project.text(file); !text.ok()) {
        auto missing = text.error();
        if (missing.code == "notFound") missing.detail = "There's no scene.json for this scene, so it isn't listed.";
        auto unread = refused(platform::spell(file.generic_wstring()), missing);
        // A linked folder above it has been reported from the listing.
        if (std::ranges::find(found.problems, unread.file, &Problem::file) == found.problems.end()) found.problems.push_back(unread);
    }
    return found;
}

// The problems of one topic's settings file, as validate words them. None when there's no file.
std::vector<Problem> checkSettings(const Project& project, std::string_view topic, const Migrations& migrations) {
    auto file = std::filesystem::path("settings") / (std::string(topic) + ".json");
    std::vector<Problem> problems;

    // checkDocument would call a missing file notFound, and a project needn't have one.
    std::error_code failed;
    if (std::filesystem::exists(project.root() / file, failed)) {
        checkDocument(project, {file, "settings", {}}, migrations, problems);
    }

    return problems;
}


std::vector<Problem> validate(const Project& project, const Schema& schema, const Migrations& migrations) {
    auto contents = project.contents();
    const auto prefabs = readPrefabs(project, schema, migrations);
    std::vector<Problem> problems;
    for (const auto& fault : contents.faults) problems.push_back(folderProblem(fault));
    for (const auto& link : contents.links) problems.push_back(folderProblem(link));

    // Every file that claims each ID, with its scene. The hub finds an object's scene from its ID alone.
    std::map<Id, std::vector<std::pair<Id, std::string>>> claimed;
    std::vector<Use> uses;
    for (const auto& document : contents.documents) {
        if (document.kind == "prefab") {
            checkPrefab(project, document.file, schema, migrations, problems);
            continue;
        }
        checkDocument(project, document, migrations, problems);
        if (document.kind != "scene") continue;

        auto found = scan(project, document.scene, schema, migrations, prefabs);
        problems.insert(problems.end(), found.loaded.problems.begin(), found.loaded.problems.end());
        for (auto& [id, file] : found.claims) claimed[id].emplace_back(document.scene, std::move(file));
        uses.insert(uses.end(), found.uses.begin(), found.uses.end());
    }

    for (const auto& [id, prefab] : prefabs) {
        auto file = platform::spell(Project::prefabFile(id).generic_wstring());
        for (const auto& [inner, object] : prefab.objects) {
            auto pointed = pointing(object, file, "objects." + inner.text() + ".", schema);
            uses.insert(uses.end(), pointed.begin(), pointed.end());
        }
    }
    auto models = checkModels(project, project.assets(migrations), uses);
    problems.insert(problems.end(), models.begin(), models.end());

    for (const auto& [id, claims] : claimed) {
        for (const auto& [scene, file] : claims) {
            auto other = std::ranges::find_if(claims, [&](const auto& claim) { return claim.first != scene; });
            if (other != claims.end())
                problems.push_back({file, 0, "taken", "id",
                                    other->second + " in another scene has the ID " + id.text() + " too. Give one of them a new ID."});
        }
    }

    // Stable, so that the problems of one file keep the order they were found in.
    std::ranges::stable_sort(problems, {}, &Problem::file);

    // A link is met by the listing and again by whoever tries to read it, and is said once.
    auto again = std::ranges::unique(problems, [](const Problem& first, const Problem& second) {
        return first.file == second.file && first.path == second.path && first.detail == second.detail;
    });
    problems.erase(again.begin(), again.end());
    return problems;
}

} // namespace orrery
