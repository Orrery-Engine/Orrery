#include "project/files.h"

#include <algorithm>
#include <cmath>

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
static Result<Id> identify(const Json& given, Id::Kind kind, const std::string& path) {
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
static Json fields(const Schema& schema, const std::string& name, const Json& given, const std::string& path,
                   std::vector<Error>& faults) {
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

        Json& kept = every[inner] = Json::Map();
        for (const auto& [name, values] : components.asMap()) kept[name] = fields(schema, name, values, path + "." + name, faults);
    }
    return every;
}

// An object's map, already at the latest version. The caller sets version.
static Reading assemble(const Json& file, const Schema& schema) {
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
        if (!file["name"].isText())
            faults.push_back(mismatch("name", "text"));
        else if (!storable(file["name"]))
            faults.push_back(unstorable("name"));
        else
            record.name = file["name"].asText();
    }
    record.parent = identified("parent", Id::Kind::object);
    record.prefab = identified("prefab", Id::Kind::prefab);
    if (file.has("overrides")) {
        if (!file.has("prefab"))
            faults.push_back({"invalid", "overrides", "Only an instance of a prefab has overrides. Add prefab, or take overrides out.", "", ""});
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

Result<Record> take(const World& world, Id id, const Migrations& migrations) {
    if (!world.has(id)) return Error{"notFound", "id", "No object has that ID. It may have been deleted.", "", id.text()};

    // The object is laid out as its file would be and read the same way, so that nothing readObject refuses gets through.
    Json file;
    file["id"] = id.text();
    file["name"] = world.name(id);
    if (auto parent = world.parent(id)) file["parent"] = parent.text();
    for (const auto& name : world.components(id)) {
        auto& values = file[name] = Json::Map();
        for (const auto& field : world.schema.find(name)->fields) values[field.name] = world.get(id, name, field.name).value();
    }

    auto reading = assemble(file, world.schema);
    if (reading.faults.empty()) {
        reading.record.version = migrations.latest("object");
        return std::move(reading.record);
    }
    auto error = reading.faults.front();
    error.code = "invalid";
    return error;
}

Result<Ok> put(World& world, const Record& record) {
    if (record.prefab)
        return Error{"invalid", "prefab", "A prefab's instance can't be loaded into a world yet. Leave its file as it is.", "", ""};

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
