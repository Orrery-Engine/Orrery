#include "project/validate.h"

#include "core/jobs.h"
#include "core/platform.h"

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

// A fault Project found in a folder, whose path is the folder.
static Problem folderProblem(Error fault) {
    auto folder = std::exchange(fault.path, "");
    return problem(std::move(folder), fault);
}

static Problem notCanonical(const std::string& file) { return {file, 0, "invalid", "", "not canonical"}; }

// One object's file, as far as it could be read. Not called Object, which world.cpp has in this namespace.
struct Entry {
    std::string file;
    Id name; // the ID the file is named by, or empty
    std::optional<Reading> reading;
    bool gone = false, canonical = true;
    std::vector<Problem> problems;

    // The ID it says it has, or failing that the one it's named by.
    Id claim() const { return reading && reading->record.id ? reading->record.id : name; }
    Id parent() const { return reading ? reading->record.parent : Id{}; }
};

static Entry open(const Project& project, const std::filesystem::path& path, const Schema& schema, const Migrations& migrations) {
    Entry object;
    object.file = platform::spell(path.generic_wstring());
    auto name = Id::parse(platform::spell(path.stem()));
    if (name.ok() && name.value().kind() == Id::Kind::object) object.name = name.value();

    auto text = project.text(path);
    if (!text.ok()) {
        // Erased since the folder was listed.
        object.gone = text.error().code == "notFound";
        if (!object.gone) object.problems.push_back(problem(object.file, text.error()));
        return object;
    }
    object.reading = examine(text.value(), schema, migrations);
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

// A scene's object files, and the ID each one claims.
struct Scan {
    Loaded loaded;
    std::vector<std::pair<Id, std::string>> claims;
};

static Scan scan(const Project& project, Id scene, const Schema& schema, const Migrations& migrations) {
    Scan found;
    auto& problems = found.loaded.problems;
    auto listed = project.objects(scene);
    if (!listed.ok()) {
        problems.push_back(folderProblem(listed.error()));
        return found;
    }

    std::vector<Entry> objects(listed.value().size());
    each(objects.size(), [&](size_t index) { objects[index] = open(project, listed.value()[index], schema, migrations); });
    std::erase_if(objects, [](const Entry& object) { return object.gone; });

    // Which file stands for each ID: the one named by it, or else the first that claims it. names has the IDs of files that
    // claim something else, so that a parent whose file holds the wrong ID is still counted as there.
    std::map<Id, size_t> holder;
    std::map<Id, std::vector<size_t>> claimants;
    std::set<Id> names;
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

    // Each ID's level, counting from 1 at the top, or 0 for one in a loop or under one. kept are the ones a world can take.
    std::map<Id, int> level;
    std::set<Id> looped, kept;
    for (const auto& [start, first] : holder) {
        // Up from here until the top, or an ID that's done, or one already passed. A list rather than recursion, as files
        // can hold a chain of any length.
        std::vector<Id> chain;
        std::map<Id, size_t> passed;
        Id above = start;
        while (holder.contains(above) && !level.contains(above) && !passed.contains(above)) {
            passed.emplace(above, chain.size());
            chain.push_back(above);
            above = objects[holder.at(above)].parent();
        }
        if (auto again = passed.find(above); again != passed.end()) looped.insert(chain.begin() + again->second, chain.end());

        // And back down, so that each one's parent is settled before it.
        for (auto step = chain.rbegin(); step != chain.rend(); ++step) {
            const auto& object = objects[holder.at(*step)];
            auto parent = object.parent();
            level[*step] = looped.contains(*step) ? 0 : !level.contains(parent) ? 1 : level[parent] ? level[parent] + 1 : 0;

            bool sound = object.reading && object.reading->faults.empty() && object.name == *step;
            bool fits = level[*step] >= 1 && level[*step] <= depthLimit;
            if (sound && fits && (!parent || kept.contains(parent))) kept.insert(*step);
        }
    }

    for (size_t index = 0; index < objects.size(); index++) {
        auto& object = objects[index];
        auto claim = object.claim();
        auto parent = object.parent();
        auto report = [&](const char* code, const char* path, std::string detail) {
            object.problems.push_back({object.file, 0, code, path, std::move(detail)});
        };

        auto id = object.reading ? object.reading->record.id : Id{};
        if (id && id != object.name) {
            report("invalid", "id", "The file's name and the ID inside it, " + id.text() + ", differ. Make them match.");
            if (const auto& all = claimants.at(id); all.size() > 1) {
                // The rightly named file if there is one, or else the first other.
                auto other = holder.at(id) != index ? holder.at(id) : all[1];
                report("taken", "id", objects[other].file + " has this ID too. Give one of them a new ID.");
            }
        }

        if (parent) {
            if (!holder.contains(parent) && !names.contains(parent))
                report("notFound", "parent",
                       "No object in this scene has the ID " + parent.text() + ". It may have been deleted. Change parent or take it out.");
            else if (looped.contains(claim) && holder.at(claim) == index)
                report("cycle", "parent", "Following parent from this object leads back to it. Take parent out of one in the loop.");
            else if (level.contains(parent) && level.at(parent) >= depthLimit)
                report("range", "parent", "Objects can only sit " + std::to_string(depthLimit) + " levels deep. Put this one higher up.");
            else if (!kept.contains(parent))
                report("invalid", "parent",
                       "Its parent " + parent.text() + " is there but was left out. The parent's own file has to be fixed first.");
        }

        if (!object.canonical) object.problems.push_back(notCanonical(object.file));
        problems.insert(problems.end(), object.problems.begin(), object.problems.end());

        if (kept.contains(claim) && holder.at(claim) == index) found.loaded.records.push_back(std::move(object.reading->record));
    }
    std::ranges::sort(found.loaded.records, {}, &Record::id);
    return found;
}

// The kind of value, in the words a mismatch uses. 60 and 60.0 are different kinds, as their bytes differ.
static const char* kind(const Json& value) {
    if (value.isBool()) return "true or false";
    if (value.isInt()) return "an integer with no decimal point";
    if (value.isNumber()) return "a number with a decimal point";
    if (value.isText()) return "text";
    if (value.isList()) return "a list";
    return value.isMap() ? "a map" : "null";
}

// What's wrong with project.json, a scene.json or a settings file.
static void inspect(const Project& project, const Project::Document& document, const Migrations& migrations,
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
            problems.push_back(problem(file, text.error()));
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
    } else if (document.kind == "settings") {
        const Json standing = Project::defaults(platform::spell(document.file.stem()), migrations);
        // A topic the engine doesn't know has no defaults to hold its keys against.
        if (!standing.asMap().empty()) {
            for (const auto& [key, value] : held.asMap()) {
                if (key == "v") continue;
                if (!standing.has(key))
                    report("unknown", key, "There's no setting by that name. Check the spelling, or take it out.");
                else if (std::string_view(kind(value)) != kind(standing[key]))
                    problems.push_back(problem(
                        file, {"mismatch", key, "That isn't the kind of value this setting takes.", kind(standing[key]), kind(value)}));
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

Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations) {
    auto found = scan(project, scene, schema, migrations).loaded;

    // Only whether it's there and opens. validate checks what's in it.
    auto file = Project::sceneFile(scene);
    if (auto text = project.text(file); !text.ok()) {
        auto missing = text.error();
        if (missing.code == "notFound") missing.detail = "There's no scene.json for this scene, so it isn't listed.";
        found.problems.push_back(problem(platform::spell(file.generic_wstring()), missing));
    }
    return found;
}

std::vector<Problem> validate(const Project& project, const Schema& schema, const Migrations& migrations) {
    auto contents = project.contents();
    std::vector<Problem> problems;
    for (const auto& fault : contents.faults) problems.push_back(folderProblem(fault));

    // Every file that claims each ID, with its scene. The hub finds an object's scene from its ID alone.
    std::map<Id, std::vector<std::pair<Id, std::string>>> claimed;
    for (const auto& document : contents.documents) {
        inspect(project, document, migrations, problems);
        if (document.kind != "scene") continue;

        auto found = scan(project, document.scene, schema, migrations);
        problems.insert(problems.end(), found.loaded.problems.begin(), found.loaded.problems.end());
        for (auto& [id, file] : found.claims) claimed[id].emplace_back(document.scene, std::move(file));
    }

    for (const auto& [id, claims] : claimed) {
        for (const auto& [scene, file] : claims) {
            auto other = std::ranges::find_if(claims, [&](const auto& claim) { return claim.first != scene; });
            if (other != claims.end())
                problems.push_back(
                    {file, 0, "taken", "id", other->second + " in another scene has this ID too. Give one of them a new ID."});
        }
    }

    // Stable, so that the problems of one file keep the order they were found in.
    std::ranges::stable_sort(problems, {}, &Problem::file);
    return problems;
}

} // namespace orrery
