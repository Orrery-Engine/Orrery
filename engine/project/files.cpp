#include "project/files.h"

#include <algorithm>
#include <cmath>
#include <ranges>

namespace orrery {

static Error unknown(std::string path) {
    return {"unknown", std::move(path), "There's no component or field by that name. Check the spelling against the schema.", "", ""};
}

static Error mismatch(std::string path, std::string want) {
    return {"mismatch", std::move(path), "That isn't the kind of value that goes here.", std::move(want), ""};
}

// Whether a file could give the value back. JSON has no NaN or infinity, and text has to be valid UTF-8. This comes before
// check, which lets NaN through and throws while quoting an infinity.
static bool storable(const Json& value) {
    if (value.isNumber()) return std::isfinite(value.asNumber());
    if (value.isText()) return parse(write(value)).ok();
    return std::ranges::all_of(value.asList(), storable) &&
           std::ranges::all_of(value.asMap(), [](const auto& entry) { return storable(entry.second); });
}

static Error unstorable(std::string path) {
    return {"invalid", std::move(path), "A file can't hold that. A number has to be finite and text has to be valid UTF-8.", "", ""};
}

// An ID of one kind, as a file spells it.
Result<Id> identify(const Json& given, Id::Kind kind, const std::string& path) {
    if (!given.isText()) return mismatch(path, "an ID");
    auto id = Id::parse(given.asText());
    if (!id.ok()) {
        auto error = id.error();
        error.path = path;
        return error;
    }
    if (id.value().kind() != kind) {
        auto want = kind == Id::Kind::prefab ? "a prefab ID, which starts p_" : "an object ID, which starts e_";
        return Error{"invalid", path, "That ID belongs to another sort of thing.", want, given.asText()};
    }
    return id;
}

// One component's fields, each known and checked. Defaults are still in, and a bad value is left out. path is what a fault
// calls the component.
static Json fields(const Schema& schema, const std::string& name, const Json& given, const std::string& path, std::vector<Error>& faults) {
    Json values = Json::Map();
    auto component = schema.find(name);
    if (!component) {
        faults.push_back(unknown(path));
        return values;
    }
    if (!given.isMap()) {
        faults.push_back(mismatch(path, "a map of fields"));
        return values;
    }

    for (const auto& [key, value] : given.asMap()) {
        auto at = path + "." + key;
        auto field = component->field(key);
        if (!field) {
            faults.push_back(unknown(at));
        } else if (!storable(value)) {
            faults.push_back(unstorable(at));
        } else if (auto checked = check(*field, value); checked.ok()) {
            values[key] = std::move(checked.value());
        } else {
            auto error = checked.error();
            error.path = at;
            faults.push_back(std::move(error));
        }
    }
    return values;
}

// What an instance changes in its prefab. A value equal to the component's default stays, as the prefab may say otherwise.
static Json overriding(const Schema& schema, const Json& given, std::vector<Error>& faults) {
    Json every = Json::Map();
    if (!given.isMap()) {
        faults.push_back(mismatch("overrides", "a map from object IDs to components"));
        return every;
    }

    for (const auto& [inner, components] : given.asMap()) {
        auto path = "overrides." + inner;
        auto id = identify(inner, Id::Kind::object, path);
        if (!id.ok()) faults.push_back(id.error());
        if (!components.isMap()) {
            faults.push_back(mismatch(path, "a map of components"));
            continue;
        }

        // A map with nothing in it changes nothing, so it isn't kept.
        Json kept = Json::Map();
        for (const auto& [name, values] : components.asMap()) {
            Json changed = fields(schema, name, values, path + "." + name, faults);
            if (!changed.asMap().empty()) kept[name] = std::move(changed);
        }
        if (!kept.asMap().empty()) every[inner] = std::move(kept);
    }
    return every;
}

Result<std::string> named(const Json& given) {
    if (!given.isText()) return mismatch("name", "text");
    if (!storable(given)) return unstorable("name");
    return given.asText();
}

Reading assemble(const Json& file, const Schema& schema) {
    Reading reading;
    auto& [record, faults] = reading;
    for (auto key : {"id", "name"})
        if (!file.has(key)) faults.push_back({"invalid", key, std::string("The file has no ") + key + ". Add it.", "", ""});

    // An ID under a key, or the empty one when the key is absent or what it holds is wrong.
    auto identified = [&](const char* key, Id::Kind kind) {
        if (!file.has(key)) return Id{};
        auto id = identify(file[key], kind, key);
        if (id.ok()) return id.value();
        faults.push_back(id.error());
        return Id{};
    };

    record.id = identified("id", Id::Kind::object);
    if (file.has("name")) {
        auto name = named(file["name"]);
        if (name.ok())
            record.name = name.value();
        else
            faults.push_back(name.error());
    }
    record.parent = identified("parent", Id::Kind::object);
    record.prefab = identified("prefab", Id::Kind::prefab);
    if (file.has("overrides")) {
        if (!file.has("prefab"))
            faults.push_back(
                {"invalid", "overrides", "Only an instance of a prefab has overrides. Add prefab, or take overrides out.", "", ""});
        record.overrides = overriding(schema, file["overrides"], faults);
    }

    for (const auto& [key, value] : file.asMap()) {
        if (key == "id" || key == "name" || key == "parent" || key == "prefab" || key == "overrides" || key == "v") continue;

        // A default left in would give the same data two spellings.
        const Json checked = fields(schema, key, value, key, faults);
        Json differing = Json::Map();
        for (const auto& [name, held] : checked.asMap())
            if (held != schema.find(key)->field(name)->fallback) differing[name] = held;
        record.components[key] = std::move(differing);
    }
    return reading;
}

Reading examine(std::string_view text, const Schema& schema, const Migrations& migrations) {
    auto file = parse(text);
    if (!file.ok()) return {{}, {file.error()}};
    auto lifted = migrations.lift("object", file.value());
    if (!lifted.ok()) return {{}, {lifted.error()}};

    auto reading = assemble(file.value(), schema);
    reading.record.version = migrations.latest("object");
    return reading;
}

Result<Record> readObject(std::string_view text, const Schema& schema, const Migrations& migrations) {
    auto reading = examine(text, schema, migrations);
    if (!reading.faults.empty()) return reading.faults.front();
    return std::move(reading.record);
}

std::string writeObject(const Record& record) {
    Json file = Json::Map();
    for (const auto& [name, values] : record.components) file[name] = values;
    file["id"] = record.id.text();
    file["name"] = record.name;
    if (record.parent) file["parent"] = record.parent.text();
    if (record.prefab) file["prefab"] = record.prefab.text();
    if (!record.overrides.asMap().empty()) file["overrides"] = record.overrides;
    file["v"] = record.version;
    return write(file);
}

// The error with the object it was met in put in front of its path.
static Error inObject(const std::string& path, Error error) {
    error.path = error.path.empty() ? path : path + "." + error.path;
    return error;
}


// Puts what scene.read gives into an empty world. The objects come from another program, so each
// is checked as a file is.
Result<Ok> fill(World& world, const Json& objects, const Migrations& migrations) {
    if (!objects.isMap()) {
        return mismatch("objects", "a map from object IDs to objects");
    }

    std::vector<Record> records;

    for (const auto& [id, object] : objects.asMap()) {
        const auto path = "objects." + id;
        if (!object.isMap()) {
            return mismatch(path, "an object's map");
        }

        Json file = object;
        file["id"] = id;

        auto record = readObject(write(file), world.schema, migrations);
        if (!record.ok()) {
            return inObject(path, record.error());
        }

        records.push_back(std::move(record.value()));
    }

    for (const auto& record : ordered(std::move(records))) {
        auto placed = put(world, record);
        if (!placed.ok()) {
            return inObject("objects." + record.id.text(), placed.error());
        }
    }

    return Ok{};
}


Result<Record> plain(const World& world, Id id, const Migrations& migrations) {
    if (!world.has(id)) return Error{"notFound", "id", "No object has that ID. It may have been deleted.", "", id.text()};

    return plain(world.copy(id), world.schema, migrations);
}


// The same record from a copy of the object. The schema is the one its world was made with.
Result<Record> plain(const Copy& object, const Schema& schema, const Migrations& migrations) {
    // The object is laid out as its file would be and read the same way, so that nothing readObject refuses gets through.
    Json file;
    file["id"] = object.id.text();
    file["name"] = object.name;
    if (object.parent) {
        file["parent"] = object.parent.text();
    }

    for (const auto& [component, held] : object.components) {
        auto& values = file[component->name] = Json::Map();
        for (const auto& field : component->fields) {
            values[field.name] = field.read(held.get());
        }
    }

    auto reading = assemble(file, schema);
    if (reading.faults.empty()) {
        reading.record.version = migrations.latest("object");
        return std::move(reading.record);
    }
    auto error = reading.faults.front();
    error.code = "invalid";
    return error;
}

// What one object of an instance holds that its prefab didn't give it, added to overrides.
static Result<Ok> differences(const World& world, Id id, const Migrations& migrations, Json& overrides) {
    const Origin& origin = *world.origin(id);
    const auto path = "overrides." + origin.inner.text();
    auto now = plain(world, id, migrations);
    if (!now.ok()) {
        auto error = now.error();
        // A value's path is a component and a field, and says whose it is. name and parent are the instance's own.
        if (error.path.find('.') != std::string::npos) error.path = path + "." + error.path;
        return error;
    }
    const auto& components = now.value().components;
    if (!std::ranges::equal(std::views::keys(components), std::views::keys(origin.components)))
        return Error{"invalid", path, "An object of an instance can't gain or lose a component, as its file can't say so.", "", ""};

    for (const auto& [name, values] : components)
        for (const auto& field : world.schema.find(name)->fields) {
            const Json& own = origin.components.at(name);
            const Json& held = values.has(field.name) ? values[field.name] : field.fallback;
            if (held != (own.has(field.name) ? own[field.name] : field.fallback)) overrides[origin.inner.text()][name][field.name] = held;
        }
    return Ok{};
}

Result<Record> take(const World& world, Id id, const Migrations& migrations) {
    const Origin* origin = world.has(id) ? world.origin(id) : nullptr;
    if (!origin || origin->instance != id) return plain(world, id, migrations);

    // The instance's own object and the others its prefab made, all of which are under it.
    Json overrides = Json::Map();
    std::vector<Id> members{id};
    for (size_t each = 0; each < members.size(); each++) {
        auto compared = differences(world, members[each], migrations, overrides);
        if (!compared.ok()) return compared.error();
        for (auto child : world.children(members[each]))
            if (auto made = world.origin(child); made && made->instance == id) members.push_back(child);
    }

    auto record = plain(world, id, migrations);
    record.value().components.clear();
    record.value().prefab = origin->prefab;
    record.value().overrides = std::move(overrides);
    return record;
}

Result<Ok> put(World& world, const Record& record) {
    if (record.prefab)
        return Error{"invalid", "prefab", "An instance can't be loaded without its prefab. Put it with the prefabs.", "", ""};
    if (record.parent && world.has(record.parent) && world.inner(record.parent))
        return Error{"invalid", "parent",
                     "That object is part of a prefab's instance, and only its prefab puts objects under it. Use the instance itself.", "",
                     record.parent.text()};

    auto created = world.create(record.id, record.name, record.parent);
    if (!created.ok()) return created.error();

    auto fill = [&]() -> Result<Ok> {
        for (const auto& [component, values] : record.components) {
            auto added = world.add(record.id, component);
            if (!added.ok()) return added.error();
            for (const auto& [field, value] : values.asMap()) {
                auto set = world.set(record.id, component, field, value);
                if (!set.ok()) return set.error();
            }
        }
        return Ok{};
    };
    auto filled = fill();
    if (!filled.ok()) world.destroy(record.id);
    return filled;
}

Levels levels(const std::map<Id, Id>& parents) {
    Levels found;
    auto& [level, looped] = found;
    for (const auto& [start, first] : parents) {
        // Up from here until the top, or an ID that's done, or one already passed. A list rather than recursion, as files
        // can hold a chain of any length.
        std::vector<Id> chain;
        std::map<Id, size_t> passed;
        Id above = start;
        while (parents.contains(above) && !level.contains(above) && !passed.contains(above)) {
            passed.emplace(above, chain.size());
            chain.push_back(above);
            above = parents.at(above);
        }
        if (auto again = passed.find(above); again != passed.end()) looped.insert(chain.begin() + again->second, chain.end());

        // And back down, so that each one's parent is settled before it.
        for (auto step = chain.rbegin(); step != chain.rend(); ++step) {
            auto parent = parents.at(*step);
            level[*step] = looped.contains(*step) ? 0 : !level.contains(parent) ? 1 : level[parent] ? level[parent] + 1 : 0;
        }
    }
    return found;
}

std::vector<Record> ordered(std::vector<Record> records) {
    // By ID, and two files that claim one ID by their bytes, so that the order given makes no difference.
    std::ranges::sort(records, [](const Record& first, const Record& second) {
        if (first.id != second.id) return first.id < second.id;
        return writeObject(first) < writeObject(second);
    });

    std::multimap<Id, size_t> waiting; // places in records, by parent
    for (size_t each = 0; each < records.size(); each++) waiting.emplace(records[each].parent, each);

    // A list still to visit rather than recursion, as a file can hold a chain of any depth.
    std::vector<size_t> placed;
    size_t visited = 0;
    auto place = [&](Id parent) {
        auto [first, last] = waiting.equal_range(parent);
        for (auto each = first; each != last; ++each) placed.push_back(each->second);
        waiting.erase(first, last);
    };
    auto follow = [&] {
        for (; visited < placed.size(); visited++) place(records[placed[visited]].id);
    };
    place(Id{});
    follow();

    // Then what's under a parent that isn't among these, such as a deleted subtree going back under an object still in the world.
    for (const auto& record : records)
        if (!std::ranges::binary_search(records, record.parent, {}, &Record::id)) place(record.parent);
    follow();

    // What's left is in a loop or hangs from one.
    auto reached = placed.size();
    for (const auto& [parent, each] : waiting) placed.push_back(each);
    std::sort(placed.begin() + reached, placed.end());

    std::vector<Record> sorted;
    sorted.reserve(records.size());
    for (auto each : placed) sorted.push_back(std::move(records[each]));
    return sorted;
}

} // namespace orrery
