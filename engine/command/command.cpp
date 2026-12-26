#include "command/command.h"

#include "command/move.h"
#include "project/files.h"

#include <algorithm>
#include <iterator>
#include <map>

namespace orrery {

static Error invalid(std::string path, std::string want) {
    return {"invalid", std::move(path), "A param is missing or isn't what goes there.", std::move(want), ""};
}

static Error mismatch(std::string path, std::string want) {
    return {"mismatch", std::move(path), "That isn't the kind of value that goes here.", std::move(want), ""};
}

// A param that has to be an ID.
static Result<Id> identify(const Json& given, const char* name) {
    auto id = Id::parse(given.asText());
    if (id.ok()) return id;
    auto error = id.error();
    error.path = name;
    return error;
}

// A param that has to name an object in the world.
Result<Id> existing(const World& world, const Json& params, const char* name) {
    auto id = identify(params[name], name);
    if (!id.ok() || world.has(id.value())) return id;
    return Error{"notFound", name, "No object has that ID. It may have been deleted.", "", id.value().text()};
}

// Everything under an object at any depth. A list still to visit rather than recursion.
static std::vector<Id> below(const World& world, Id id) {
    auto found = world.children(id);
    for (size_t each = 0; each < found.size(); each++) {
        auto under = world.children(found[each]);
        found.insert(found.end(), under.begin(), under.end());
    }
    return found;
}

// The object.create that would make this object. An instance's overrides aren't in it.
Command recreate(const Record& record) {
    Json params;
    params["id"] = record.id.text();
    params["name"] = record.name;
    if (record.parent) params["parent"] = record.parent.text();
    if (record.prefab)
        params["prefab"] = record.prefab.text();
    else
        params["components"] = Json::Map(record.components);
    return {"object.create", std::move(params), ""};
}

// A value on one line, as an error quotes it.
static std::string quoted(const Json& value) {
    auto text = write(value);
    text.pop_back();
    return text;
}

static Result<Applied> create(World& world, const Json& params, Random& ids, const Migrations& migrations, const Prefabs& prefabs) {
    if (!params.has("name")) return invalid("name", "text");
    if (params.has("components") && !params["components"].isMap()) return mismatch("components", "a map from components to fields");

    // The params are laid out as the object's file and read the same way, so every value is checked before the world is
    // touched and nothing gets in that a file couldn't hold. A component's name is checked first, as one called parent or v
    // would otherwise be taken for that key of the file.
    Json file;
    for (const auto& [name, values] : params["components"].asMap()) {
        if (!world.schema.find(name))
            return Error{"unknown", name, "There's no component by that name. Check the spelling against the schema.", "", ""};
        file[name] = values;
    }

    Id id;
    if (params.has("id")) {
        auto given = identify(params["id"], "id");
        if (!given.ok()) return given.error();
        id = given.value();
    } else {
        id = Id::make(Id::Kind::object, ids);
    }
    file["id"] = id.text();
    file["name"] = params["name"];
    if (!params["parent"].isNull()) {
        auto parent = identify(params["parent"], "parent");
        if (!parent.ok()) return parent.error();
        file["parent"] = parent.value().text();
    }
    if (params.has("prefab")) file["prefab"] = params["prefab"];
    // Without this a file with no v counts as version 1, and would be migrated.
    file["v"] = migrations.latest("object");

    auto record = readObject(write(file), world.schema, migrations);
    if (!record.ok()) return record.error();
    // Refuses a taken ID, a missing parent, too deep a chain and an unknown prefab before it changes anything.
    auto added = put(world, record.value(), prefabs);
    if (!added.ok()) return added.error();

    Applied applied;
    applied.result["id"] = id.text();
    applied.inverse = {{"object.delete", Json::Map{{"id", id.text()}}, ""}};
    applied.touched = {{id, ""}};
    // What a prefab put under it. A new object has nothing else there.
    for (auto each : below(world, id)) applied.touched.push_back({each, ""});
    applied.saved = {id};
    return applied;
}

// The object.set commands that put an instance's overrides in. root is the ID its own object has in the prefab.
std::vector<Command> restoring(const Record& instance, Id root) {
    std::vector<Command> sets;

    for (const auto& [key, components] : instance.overrides.asMap()) {
        const auto inner = Id::parse(key).value();
        const auto object = inner == root ? instance.id : derive(instance.id, inner);

        for (const auto& [component, values] : components.asMap())
            for (const auto& [field, value] : values.asMap()) {
                Json::Map back{{"id", object.text()}, {"path", component + "." + field}, {"value", value}};
                sets.push_back({"object.set", std::move(back), ""});
            }
    }

    return sets;
}

static Result<Applied> destroy(World& world, const Json& params, Random&, const Migrations& migrations, const Prefabs&) {
    auto id = existing(world, params, "id");
    if (!id.ok()) return id.error();
    if (world.inner(id.value())) {
        const auto instance = world.origin(id.value())->instance.text();
        return Error{"invalid", "id",
                     "That object is part of a prefab's instance and can't be deleted by itself. Delete the instance, " + instance +
                         ", instead.",
                     "", instance};
    }

    // Every object is taken before any is destroyed, as take can refuse. An inner object is in its instance's record.
    Applied applied;
    auto going = below(world, id.value());
    going.push_back(id.value());
    std::vector<Record> records;
    std::map<Id, Id> roots; // by instance, the ID its own object has in the prefab
    for (auto each : going) {
        if (world.inner(each)) {
            applied.unfiled.push_back(each);
            continue;
        }
        auto record = take(world, each, migrations);
        if (!record.ok()) return record.error();
        if (auto origin = world.origin(each)) roots.emplace(each, origin->inner);
        records.push_back(std::move(record.value()));
    }

    const auto gone = world.destroy(id.value());
    std::ranges::sort(applied.unfiled);
    std::ranges::set_difference(gone, applied.unfiled, std::back_inserter(applied.erased));
    Json::List deleted;
    for (auto each : gone) {
        deleted.push_back(each.text());
        applied.touched.push_back({each, ""});
    }
    applied.result["deleted"] = std::move(deleted);

    // The overrides go back once every object is, as a set needs its object there.
    std::vector<Command> sets;
    for (const auto& record : ordered(std::move(records))) {
        applied.inverse.push_back(recreate(record));
        if (!record.prefab) continue;

        const auto back = restoring(record, roots.at(record.id));
        sets.insert(sets.end(), back.begin(), back.end());
    }
    applied.inverse.insert(applied.inverse.end(), sets.begin(), sets.end());
    return applied;
}

// A value for name, parent or a field, as the world would hold it. field is null for name and parent.
Result<Json> accept(const Field* field, const std::string& path, const Json& given) {
    // The command line can hand over text that is not valid UTF-8, and no file could give it back.
    if (!parse(write(given)).ok()) return invalid(path, "valid UTF-8 text");
    if (field) {
        auto checked = check(*field, given);
        if (checked.ok()) return checked;
        auto error = checked.error();
        error.path = path; // check knows only the field's name
        return error;
    }
    if (path == "name") {
        if (!given.isText()) return mismatch(path, "text");
        return given;
    }
    if (given.isNull()) return given;
    auto parent = identify(given, "parent");
    if (!parent.ok()) return parent.error();
    return given;
}

Error unknownPath(const std::string& path) {
    return {"unknown", path, "There's no component or field by that name. Check the spelling against the schema.", "", ""};
}

std::optional<Error> refuseInner(const World& world, Id id, const std::string& path) {
    if (!world.inner(id)) {
        return {};
    }

    const auto instance = world.origin(id)->instance.text();
    return Error{"invalid", path,
                 "An object in a prefab's instance keeps the prefab's name and parent. Rename or move the instance, " + instance +
                     ", instead.",
                 "", instance};
}

std::optional<Error> refuseParent(const World& world, Id parent) {
    if (!parent || !world.has(parent) || !world.inner(parent)) {
        return {};
    }

    return Error{"invalid", "parent",
                 "That object is part of a prefab's instance, and only its prefab puts objects under it. Use the instance itself.", "",
                 parent.text()};
}

static Result<Applied> set(World& world, const Json& params, Random&, const Migrations&, const Prefabs&) {
    auto id = existing(world, params, "id");
    if (!id.ok()) return id.error();
    if (!params["path"].isText()) return invalid("path", "name, parent or component.field");
    // Null is a value here, so leaving it out has to be told apart.
    if (!params.has("value")) return invalid("value", "a value");

    auto path = params["path"].asText();
    std::string component, member;
    const Field* field = nullptr;
    if (path != "name" && path != "parent") {
        auto dot = path.find('.');
        if (dot != std::string::npos) {
            component = path.substr(0, dot);
            member = path.substr(dot + 1);
            if (auto known = world.schema.find(component)) field = known->field(member);
        }
        if (!field) return unknownPath(path);
    }

    // Overrides hold only component fields.
    if (!field) {
        if (auto refused = refuseInner(world, id.value(), path)) return *refused;
    }

    auto value = accept(field, path, params["value"]);
    if (!value.ok()) return value.error();

    Json was;
    if (field) {
        auto held = world.get(id.value(), component, member);
        if (!held.ok()) return held.error();
        was = held.value();
    } else if (path == "name") {
        was = world.name(id.value());
    } else if (auto parent = world.parent(id.value())) {
        was = parent.text();
    }

    if (params.has("expect")) {
        auto expect = accept(field, path, params["expect"]);
        if (!expect.ok()) return expect.error();
        if (expect.value() != was)
            return Error{"stale", path, "It changed since you read it. Read it again before you set it.", quoted(expect.value()),
                         quoted(was)};
    }

    if (field) {
        auto written = world.set(id.value(), component, member, value.value());
        if (!written.ok()) return written.error();
    } else if (path == "name") {
        world.rename(id.value(), value.value().asText());
    } else {
        // Null has no text, and no text parses to the empty ID, which is the top.
        auto parent = value.value().isNull() ? Id{} : Id::parse(value.value().asText()).value();
        if (auto refused = refuseParent(world, parent)) return *refused;
        auto moved = world.reparent(id.value(), parent);
        if (!moved.ok()) return moved.error();
    }

    Applied applied;
    applied.result["was"] = was;
    applied.inverse = {{"object.set", Json::Map{{"id", id.value().text()}, {"path", path}, {"value", was}}, ""}};
    applied.touched = {{id.value(), path}};
    auto origin = world.origin(id.value());
    applied.saved = {origin ? origin->instance : id.value()}; // an inner object is saved in its instance's file
    return applied;
}

// Puts an object under another and keeps it where it stands, or gives it the transform it's told to.
static Result<Applied> relocate(World& world, const Json& params, Random&, const Migrations&, const Prefabs&) {
    // Worked out before the object moves, as it's where it stands now that's kept.
    auto parts = movedParts(world, params);
    if (!parts.ok()) {
        return parts.error();
    }

    const auto id = Id::parse(params["id"].asText()).value();
    const Id parent = params["parent"].isNull() ? Id{} : Id::parse(params["parent"].asText()).value();
    const Id above = world.parent(id);
    const Json was = above ? Json(above.text()) : Json();

    // The last thing that can refuse, so nothing has changed when it does.
    auto reparented = world.reparent(id, parent);
    if (!reparented.ok()) {
        return reparented.error();
    }

    Applied applied;
    applied.touched = {{id, "parent"}};
    Json::Map old;

    for (const auto& [name, value] : parts.value()) {
        old[name] = world.get(id, "transform", name).value();
        world.set(id, "transform", name, value).value();
        applied.touched.push_back({id, "transform." + name});
    }

    applied.result["transform"] = std::move(parts.value());
    Json::Map back{{"id", id.text()}, {"parent", was}, {"transform", std::move(old)}};
    applied.inverse = {{"object.move", std::move(back), ""}};
    auto origin = world.origin(id);
    applied.saved = {origin ? origin->instance : id};
    return applied;
}

static Result<Applied> add(World& world, const Json& params, Random&, const Migrations&, const Prefabs&) {
    auto id = existing(world, params, "id");
    if (!id.ok()) return id.error();
    if (!params["component"].isText()) return invalid("component", "a component's name");
    // Overrides can't say that a component came or went.
    if (world.origin(id.value()))
        return Error{"invalid", "component",
                     "An instance's objects have the components its prefab gives them. Put this one on a new object under the instance.",
                     "", id.value().text()};

    auto component = params["component"].asText();
    auto added = world.add(id.value(), component);
    if (!added.ok()) return added.error();

    Applied applied;
    applied.inverse = {{"object.remove", Json::Map{{"id", id.value().text()}, {"component", component}}, ""}};
    applied.touched = {{id.value(), component}};
    applied.saved = {id.value()};
    return applied;
}

static Result<Applied> remove(World& world, const Json& params, Random&, const Migrations& migrations, const Prefabs&) {
    auto id = existing(world, params, "id");
    if (!id.ok()) return id.error();
    if (!params["component"].isText()) return invalid("component", "a component's name");
    if (world.origin(id.value()))
        return Error{"invalid", "component",
                     "An instance's objects have the components its prefab gives them. Set the fields to what you want instead.", "",
                     id.value().text()};

    // Taken first, for the values the component holds.
    auto component = params["component"].asText();
    auto record = take(world, id.value(), migrations);
    if (!record.ok()) return record.error();
    auto removed = world.remove(id.value(), component);
    if (!removed.ok()) return removed.error();

    Applied applied;
    applied.inverse = {{"object.add", Json::Map{{"id", id.value().text()}, {"component", component}}, ""}};
    const auto& values = record.value().components.at(component);
    for (const auto& [field, value] : values.asMap()) {
        Json::Map back{{"id", id.value().text()}, {"path", component + "." + field}, {"value", value}};
        applied.inverse.push_back({"object.set", std::move(back), ""});
    }
    applied.touched = {{id.value(), component}};
    applied.saved = {id.value()};
    return applied;
}

static Result<Applied> get(World& world, const Json& params, Random&, const Migrations& migrations, const Prefabs&) {
    auto id = existing(world, params, "id");
    if (!id.ok()) return id.error();
    auto record = take(world, id.value(), migrations);
    if (!record.ok()) return record.error();
    // An instance's file holds only what differs from its prefab, so its values go in too.
    if (record.value().prefab) {
        const auto whole = plain(world, id.value(), migrations);
        record.value().components = whole.value().components;
    }
    auto file = parse(writeObject(record.value()));
    if (!file.ok()) return file.error();

    Applied applied;
    applied.result = std::move(file.value());
    return applied;
}

static Result<Applied> list(World& world, const Json& params, Random&, const Migrations&, const Prefabs&) {
    std::vector<Id> found;
    if (params.has("under")) {
        auto under = existing(world, params, "under");
        if (!under.ok()) return under.error();
        found = below(world, under.value());
        std::ranges::sort(found);
    } else {
        found = world.all();
    }

    Json::List objects;
    for (auto each : found) objects.push_back(Json::Map{{"id", each.text()}, {"name", world.name(each)}});

    Applied applied;
    applied.result["objects"] = std::move(objects);
    return applied;
}

// Makes an object and everything under it into a prefab, and puts an instance of it where the object was. The other objects
// come back under the IDs the instance gives them, so their old ones go. Unlike any other command it gives back a new
// prefab, in Applied::prefab, whose file the caller has to write.
static Result<Applied> extract(World& world, const Json& params, Random& ids, const Migrations& migrations, const Prefabs& prefabs) {
    auto from = existing(world, params, "from");
    if (!from.ok()) return from.error();
    const auto top = from.value();
    if (world.inner(top))
        return Error{"invalid", "from", "That object is inside a prefab's instance. Make the prefab from an object that isn't.", "",
                     top.text()};

    Id id;
    if (params.has("id")) {
        auto given = identify(params["id"], Id::Kind::prefab, "id");
        if (!given.ok()) return given.error();
        id = given.value();
    } else {
        id = Id::make(Id::Kind::prefab, ids);
    }
    if (prefabs.contains(id)) return Error{"taken", "id", "A prefab already has that ID. Leave id out to get a new one.", "", id.text()};

    auto members = below(world, top);
    members.push_back(top);
    Prefab prefab{id, world.name(top), top, {}, migrations.latest("prefab")};
    std::vector<Record> records;
    for (auto each : members) {
        if (world.origin(each))
            return Error{"invalid", "from", "There's an instance of a prefab there, and a prefab can't hold one yet. Move it out first.",
                         "", each.text()};
        auto record = take(world, each, migrations);
        if (!record.ok()) return record.error();
        prefab.objects[each] = record.value();
        records.push_back(std::move(record.value()));
    }
    prefab.objects[top].parent = {};

    const auto copies = derived(prefab, top);
    for (auto each : copies)
        if (world.has(each))
            return Error{"taken", "from", "An object already has an ID that the instance would give one of its own. Delete it first.", "",
                         each.text()};

    Record instance;
    instance.id = top;
    instance.name = world.name(top);
    instance.parent = world.parent(top);
    instance.prefab = id;

    world.destroy(top);
    // Nothing is left that place could refuse, and value() throws if it ever does.
    place(world, prefab, instance).value();

    Applied applied;
    applied.result["prefab"] = id.text();
    applied.inverse = {{"object.delete", Json::Map{{"id", top.text()}}, ""}};
    for (const auto& record : ordered(std::move(records))) applied.inverse.push_back(recreate(record));

    for (auto each : members) {
        applied.touched.push_back({each, ""});
        if (each != top) applied.erased.push_back(each);
    }
    for (auto each : copies) applied.touched.push_back({each, ""});
    applied.saved = {top};
    applied.prefab = std::move(prefab);
    return applied;
}

// What there is to know about each method, in one place for apply, describe and writes.
struct Method {
    std::string_view name;
    const char* note;
    Json::Map params; // each with a note
    bool writes;
    Result<Applied> (*run)(World& world, const Json& params, Random& ids, const Migrations& migrations, const Prefabs& prefabs);
};

static const Method methods[] = {
    {"object.create",
     "Makes an object.",
     {{"name", "Text."},
      {"parent", "Optional. The ID of the object to put it under, or null for the top."},
      {"id", "Optional. An object ID nothing has yet."},
      {"components", "Optional. A map from each component to a map of its fields."},
      {"prefab", "Optional. A prefab's ID, to place an instance of it. Leave components out."}},
     true,
     create},
    {"object.delete", "Deletes an object and everything under it.", {{"id", "The object's ID."}}, true, destroy},
    {"object.set",
     "Sets one value on an object.",
     {{"id", "The object's ID."},
      {"path", "name, parent or component.field."},
      {"value", "The new value. A parent of null is the top."},
      {"expect", "Optional. What you think is there now. The set is refused as stale if it's something else."}},
     true,
     set},
    {"object.move",
     "Moves an object under another and leaves it standing where it was.",
     {{"id", "The object's ID."},
      {"parent", "The ID of the object to put it under, or null for the top."},
      {"transform",
       "Optional. A map with any of position, rotation and scale, to take these values instead. What it leaves out stays as it "
       "is. Without it they're worked out, and a pose can't be kept exactly under a parent that's turned and stretched "
       "unevenly, as a transform can't hold skew."}},
     true,
     relocate},
    {"object.add",
     "Gives an object a component, with its defaults.",
     {{"id", "The object's ID."}, {"component", "The component's name."}},
     true,
     add},
    {"object.remove",
     "Takes a component off an object.",
     {{"id", "The object's ID."}, {"component", "The component's name."}},
     true,
     remove},
    {"object.get",
     "Gives an object's values, laid out as its file is. An instance has its prefab and overrides too.",
     {{"id", "The object's ID."}},
     false,
     get},
    {"object.list", "Lists objects by ID and name.", {{"under", "Optional. An object's ID, to list only what's below it."}}, false, list},
    {"prefab.create",
     "Makes a prefab of an object and everything under it, and puts an instance of it where the object was.",
     {{"from", "The object's ID."}, {"id", "Optional. A prefab ID nothing has yet."}},
     true,
     extract},
};

static const Method* find(std::string_view name) {
    auto found = std::ranges::find(methods, name, &Method::name);
    return found == std::end(methods) ? nullptr : found;
}

static const Prefabs none;

Commands::Commands(const Schema& schema, const Migrations& migrations) : Commands(schema, migrations, none) {}

Commands::Commands(const Schema& schema, const Migrations& migrations, const Prefabs& prefabs)
    : schema(schema), migrations(migrations), prefabs(prefabs) {}

Result<Applied> Commands::apply(World& world, const Command& command, Random& ids) const {
    if (command.maker.empty()) return Error{"invalid", "maker", "Every command says who sent it. Set maker.", "", ""};
    auto method = find(command.method);
    if (!method) return Error{"unknown", "method", "There's no method by that name. describe lists them.", "", command.method};
    // A misspelled param would be dropped without a word, and a set with "expct" would go through with no stale check.
    for (const auto& [name, value] : command.params.asMap())
        if (!method->params.contains(name))
            return Error{"unknown", name, "The method has no param by that name. describe lists the ones it has.", "", ""};

    auto applied = method->run(world, command.params, ids, migrations, prefabs);
    if (applied.ok())
        for (auto& undo : applied.value().inverse) undo.maker = command.maker;
    return applied;
}

Json Commands::describe(const Json& params) const {
    if (params.has("method")) {
        auto method = find(params["method"].asText());
        return method ? Json(method->params) : Json();
    }
    if (params.has("component")) {
        auto component = schema.find(params["component"].asText());
        return component ? orrery::describe(*component) : Json();
    }

    Json notes;
    for (const auto& method : methods) notes[std::string(method.name)] = method.note;
    Json::List components;
    for (auto component : schema.all()) components.push_back(component->name);

    Json all;
    all["methods"] = std::move(notes);
    all["components"] = std::move(components);
    return all;
}

bool Commands::writes(std::string_view method) const {
    auto found = find(method);
    return found && found->writes;
}

} // namespace orrery
