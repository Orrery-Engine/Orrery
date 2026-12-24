#include "project/prefab.h"

#include "core/hash.h"

#include <algorithm>
#include <utility>

namespace orrery {

// One object of a prefab's file, filed under its ID. path is what a fault calls it.
static void inner(Prefab& prefab, const std::string& key, const Json& given, const Schema& schema, std::vector<Error>& faults) {
    auto path = "objects." + key;
    auto id = identify(key, Id::Kind::object, path);
    if (!id.ok()) {
        faults.push_back(id.error());
        return;
    }
    if (!given.isMap()) {
        faults.push_back({"mismatch", path, "That isn't the kind of value that goes here.", "a map", ""});
        return;
    }

    // Laid out as an object's file, so that it's checked the same way. Its ID is the key.
    Json file = Json::Map();
    for (const auto& [name, value] : given.asMap()) {
        if (name == "id" || name == "v")
            faults.push_back({"unknown", path + "." + name, "An object in a prefab has no " + name + " of its own. Take it out.", "", ""});
        else if (name == "prefab" || name == "overrides")
            faults.push_back({"invalid", path + "." + name, "A prefab can't hold an instance of a prefab yet. Take it out.", "", ""});
        else
            file[name] = value;
    }
    file["id"] = key;

    auto reading = assemble(file, schema);
    for (auto& fault : reading.faults) {
        fault.path = path + "." + fault.path;
        faults.push_back(std::move(fault));
    }
    prefab.objects[id.value()] = std::move(reading.record);
}

// Every object but the root has to hang from it.
static void connected(const Prefab& prefab, const Json& objects, std::vector<Error>& faults) {
    auto report = [&](const char* code, Id id, std::string detail) {
        faults.push_back({code, "objects." + id.text() + ".parent", std::move(detail), "", ""});
    };
    if (prefab.root && !objects.has(prefab.root.text()))
        faults.push_back({"notFound", "root", "No object of this prefab has that ID. Point root at one that's in objects.", "", ""});

    std::map<Id, Id> parents;
    for (const auto& [id, object] : prefab.objects) parents.emplace(id, object.parent);
    const auto found = levels(parents);
    for (const auto& [id, object] : prefab.objects) {
        // Asked of the file, as a parent that couldn't be read has been reported already.
        const bool under = objects[id.text()].has("parent");
        if (id == prefab.root) {
            if (under) report("invalid", id, "The root goes under nothing. Take its parent out.");
        } else if (!under) {
            report("invalid", id, "Every object but the root goes under another. Add its parent.");
        } else if (object.parent && !parents.contains(object.parent)) {
            report("notFound", id, "No object of this prefab has that ID. Change parent.");
        } else if (found.looped.contains(id)) {
            report("cycle", id, "Following parent from this object leads back to it. Change the parent of one in the loop.");
        } else if (found.level.at(id) > depthLimit) {
            report("range", id, "Objects can only sit " + std::to_string(depthLimit) + " levels deep. Put this one higher up.");
        }
    }
}

PrefabReading examinePrefab(std::string_view text, const Schema& schema, const Migrations& migrations) {
    auto parsed = parse(text);
    if (!parsed.ok()) return {{}, {parsed.error()}};
    auto lifted = migrations.lift("prefab", parsed.value());
    if (!lifted.ok()) return {{}, {lifted.error()}};
    const Json& file = parsed.value();

    PrefabReading reading;
    auto& [prefab, faults] = reading;
    prefab.version = migrations.latest("prefab");
    for (const auto& [key, value] : file.asMap())
        if (key != "id" && key != "name" && key != "objects" && key != "root" && key != "v")
            faults.push_back({"unknown", key, "A prefab's file has no such key. Take it out or check the spelling.", "", ""});
    for (auto key : {"id", "name", "objects", "root"})
        if (!file.has(key)) faults.push_back({"invalid", key, std::string("The file has no ") + key + ". Add it.", "", ""});

    auto identified = [&](const char* key, Id::Kind kind) {
        if (!file.has(key)) return Id{};
        auto id = identify(file[key], kind, key);
        if (id.ok()) return id.value();
        faults.push_back(id.error());
        return Id{};
    };
    prefab.id = identified("id", Id::Kind::prefab);
    if (file.has("name")) {
        auto name = named(file["name"]);
        if (name.ok())
            prefab.name = name.value();
        else
            faults.push_back(name.error());
    }
    prefab.root = identified("root", Id::Kind::object);

    if (!file.has("objects")) return reading;
    const Json& objects = file["objects"];
    if (!objects.isMap()) {
        faults.push_back({"mismatch", "objects", "That isn't the kind of value that goes here.", "a map from object IDs to objects", ""});
        return reading;
    }
    for (const auto& [key, value] : objects.asMap()) inner(prefab, key, value, schema, faults);
    connected(prefab, objects, faults);
    return reading;
}

Result<Prefab> readPrefab(std::string_view text, const Schema& schema, const Migrations& migrations) {
    auto reading = examinePrefab(text, schema, migrations);
    if (!reading.faults.empty()) return reading.faults.front();
    return std::move(reading.prefab);
}

std::string writePrefab(const Prefab& prefab) {
    Json objects = Json::Map();
    for (const auto& [id, record] : prefab.objects) {
        Json& object = objects[id.text()] = Json::Map(record.components);
        object["name"] = record.name;
        if (record.parent) object["parent"] = record.parent.text();
    }

    Json file;
    file["id"] = prefab.id.text();
    file["name"] = prefab.name;
    file["objects"] = std::move(objects);
    file["root"] = prefab.root.text();
    file["v"] = prefab.version;
    return write(file);
}

Id derive(Id instance, Id inner) {
    // The top 4 bits are cleared, which is the kind of an object's ID.
    return {fnv(instance.text() + "/" + inner.text()) & ~uint64_t{0} >> 4};
}

// The ID one of the prefab's objects has in this instance.
static Id copy(const Prefab& prefab, Id instance, Id inner) { return inner == prefab.root ? instance : derive(instance, inner); }

std::vector<Id> derived(const Prefab& prefab, Id instance) {
    std::vector<Id> every;
    for (const auto& [inner, object] : prefab.objects)
        if (inner != prefab.root) every.push_back(derive(instance, inner));

    return every;
}

// What the prefab gives one object of an instance. A reference to another object of the prefab points at this instance's copy.
static std::map<std::string, Json> given(const Prefab& prefab, Id instance, Id inner, const Schema& schema) {
    auto components = prefab.objects.at(inner).components;
    for (auto& [name, values] : components)
        for (const auto& field : schema.find(name)->fields) {
            if (field.kind != Field::Kind::ref || !values.has(field.name)) continue;
            auto target = Id::parse(std::as_const(values)[field.name].asText());
            if (target.ok() && prefab.objects.contains(target.value())) values[field.name] = copy(prefab, instance, target.value()).text();
        }
    return components;
}

std::vector<Error> unplaceable(const Prefab& prefab, const Record& instance) {
    std::vector<Error> faults;
    for (const auto& [name, values] : instance.components)
        faults.push_back(
            {"invalid", name, "An instance takes its components from its prefab. Move this into overrides or take it out.", "", ""});

    for (const auto& [key, components] : instance.overrides.asMap()) {
        auto path = "overrides." + key;
        auto id = Id::parse(key);
        auto object = id.ok() ? prefab.objects.find(id.value()) : prefab.objects.end();
        if (object == prefab.objects.end()) {
            faults.push_back({"notFound", path, "The prefab has no object with that ID. Fix the ID or take it out.", "", ""});
            continue;
        }
        for (const auto& [name, values] : components.asMap())
            if (!object->second.components.contains(name))
                faults.push_back({"notFound", path + "." + name,
                                  "The prefab's object doesn't have that component. Add it to the prefab or take it out.", "", ""});
    }
    return faults;
}

std::vector<std::string> repeated(const Prefab& prefab, const Record& instance, const Schema& schema) {
    std::vector<std::string> paths;
    for (const auto& [key, components] : instance.overrides.asMap()) {
        const auto standing = given(prefab, instance.id, Id::parse(key).value(), schema);
        for (const auto& [name, values] : components.asMap())
            for (const auto& [field, value] : values.asMap()) {
                const Json& own = standing.at(name);
                if (value == (own.has(field) ? own[field] : schema.find(name)->field(field)->fallback))
                    paths.push_back("overrides." + key + "." + name + "." + field);
            }
    }
    return paths;
}

Result<Ok> place(World& world, const Prefab& prefab, const Record& instance) {
    if (auto faults = unplaceable(prefab, instance); !faults.empty()) return faults.front();

    std::vector<Record> records;
    std::map<Id, Origin> origins;
    for (const auto& [inner, object] : prefab.objects) {
        const bool root = inner == prefab.root;
        Record record;
        record.id = copy(prefab, instance.id, inner);
        record.name = root ? instance.name : object.name;
        record.parent = root ? instance.parent : copy(prefab, instance.id, object.parent);
        record.components = given(prefab, instance.id, inner, world.schema);
        origins[record.id] = {prefab.id, instance.id, inner, record.components};
        for (const auto& [name, values] : instance.overrides[inner.text()].asMap())
            for (const auto& [field, value] : values.asMap()) record.components[name][field] = value;
        records.push_back(std::move(record));
    }

    // The origins go on last, as put refuses anything under an inner object.
    bool rooted = false;
    for (const auto& record : ordered(std::move(records))) {
        auto added = put(world, record);
        if (!added.ok()) {
            // Everything that went in is under the instance's own object.
            if (rooted) world.destroy(instance.id);
            return added.error();
        }
        rooted = rooted || record.id == instance.id;
    }
    for (auto& [id, origin] : origins) world.attach(id, std::move(origin));
    return Ok{};
}

Result<Ok> put(World& world, const Record& record, const Prefabs& prefabs) {
    if (!record.prefab) return put(world, record);
    auto found = prefabs.find(record.prefab);
    if (found == prefabs.end())
        return Error{"notFound", "prefab", "No prefab with that ID was loaded. Bring its file back or fix what's wrong in it.", "",
                     record.prefab.text()};
    return place(world, found->second, record);
}

} // namespace orrery
