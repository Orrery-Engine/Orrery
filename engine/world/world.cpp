#include "world/world.h"

#include "core/hash.h"

// Only flecs's C API is used here, and its C++ half takes long to compile.
#define FLECS_NO_CPP
#include <flecs.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

namespace orrery {

// flecs calls these to make, move and unmake components. Each is handed a run of them, and the hooks' ctx says which component.
static const Component& described(const ecs_type_info_t* info) { return *static_cast<const Component*>(info->hooks.ctx); }

static void construct(void* at, int32_t count, const ecs_type_info_t* info) {
    const auto& component = described(info);
    for (int32_t each = 0; each < count; each++) component.lifetime.construct(static_cast<std::byte*>(at) + each * component.size);
}

static void relocate(void* to, void* from, int32_t count, const ecs_type_info_t* info) {
    const auto& component = described(info);
    for (int32_t each = 0; each < count; each++) {
        auto step = each * component.size;
        component.lifetime.relocate(static_cast<std::byte*>(to) + step, static_cast<std::byte*>(from) + step);
    }
}

static void assign(void* to, void* from, int32_t count, const ecs_type_info_t* info) {
    const auto& component = described(info);
    for (int32_t each = 0; each < count; each++) {
        auto step = each * component.size;
        component.lifetime.assign(static_cast<std::byte*>(to) + step, static_cast<std::byte*>(from) + step);
    }
}

static void destruct(void* at, int32_t count, const ecs_type_info_t* info) {
    const auto& component = described(info);
    for (int32_t each = 0; each < count; each++) component.lifetime.destroy(static_cast<std::byte*>(at) + each * component.size);
}

struct Object {
    ecs_entity_t entity;
    std::string name; // held here because flecs wants names unique among siblings, and ours needn't be
    std::optional<Origin> origin;
};

// A component flecs has been told about.
struct Registered {
    const Component* component;
    ecs_entity_t handle;
};


// Copies a component's struct into memory of its own, which what comes back frees.
static std::unique_ptr<void, Copy::Discard> duplicate(const Component& component, const void* from) {
    const auto align = std::align_val_t{component.align};
    void* values = ::operator new(component.size, align);

    // Nothing owns the memory until the copy is made, so a copy that throws frees it here.
    try {
        component.lifetime.copy(values, from);
    } catch (...) {
        ::operator delete(values, align);
        throw;
    }

    return {values, Copy::Discard{&component}};
}


void Copy::Discard::operator()(void* values) const {
    component->lifetime.destroy(values);
    ::operator delete(values, std::align_val_t{component->align});
}


struct World::Store {
    ecs_world_t* ecs = ecs_mini();
    // Every entity carries its own ID in this component, to get from a flecs parent or child back to ours.
    ecs_entity_t identity = 0;
    std::map<Id, Object> objects;
    // The components flecs has been told about, by name. Each is added when first used.
    std::map<std::string, Registered, std::less<>> registered;

    Store() {
        ecs_component_desc_t wanted{};
        wanted.type.size = sizeof(Id);
        wanted.type.alignment = alignof(Id);
        identity = ecs_component_init(ecs, &wanted);
    }
    ~Store() { ecs_fini(ecs); }

    ecs_entity_t handle(const Component& component) {
        auto found = registered.find(component.name);
        if (found != registered.end()) return found->second.handle;

        ecs_component_desc_t wanted{};
        wanted.type.size = static_cast<ecs_size_t>(component.size);
        wanted.type.alignment = static_cast<ecs_size_t>(component.align);
        wanted.type.hooks.ctor = construct;
        wanted.type.hooks.move_ctor = relocate;
        wanted.type.hooks.move = assign;
        wanted.type.hooks.dtor = destruct;
        wanted.type.hooks.ctx = const_cast<Component*>(&component);
        auto made = ecs_component_init(ecs, &wanted);
        registered.emplace(component.name, Registered{&component, made});
        return made;
    }

    // 0 when the object hasn't got the component.
    ecs_entity_t held(ecs_entity_t entity, std::string_view component) const {
        auto found = registered.find(component);
        return found != registered.end() && ecs_has_id(ecs, entity, found->second.handle) ? found->second.handle : 0;
    }

    Id id(ecs_entity_t entity) const { return *static_cast<const Id*>(ecs_get_id(ecs, entity, identity)); }

    // The ID of what the entity is under, or the empty one at the top.
    Id parent(ecs_entity_t entity) const {
        auto above = ecs_get_target(ecs, entity, EcsChildOf, 0);
        return above ? id(above) : Id{};
    }

    // The object as it is now, with its components in memory of their own.
    Copy copy(Id id, const Object& object) const {
        Copy copied{id, parent(object.entity), object.name, {}};
        copied.components.reserve(registered.size());

        for (const auto& [name, known] : registered) {
            // Null when the object hasn't got the component.
            if (const void* held = ecs_get_id(ecs, object.entity, known.handle)) {
                copied.components.push_back({known.component, duplicate(*known.component, held)});
            }
        }

        return copied;
    }
};

// What's wrong, as every refusal here words it.
static Error noObject(Id id, const char* path = "id") {
    return {"notFound", path, "No object has that ID. It may have been deleted.", "", id.text()};
}

static Error noComponent(std::string path) {
    return {"unknown", std::move(path), "There's no component or field by that name. Check the spelling against the schema.", "", ""};
}

static Error notHeld(Id id, std::string path) {
    return {"notFound", std::move(path), "The object doesn't have that component. Add it first.", "", id.text()};
}

static Error tooDeep(Id parent) {
    auto limit = std::to_string(depthLimit) + " levels";
    return {"range", "parent", "Objects can only sit " + limit + " deep. Put it higher up.", "at most " + limit, parent.text()};
}

// The level an object is at: 1 at the top, and 0 for the empty ID.
static int level(const World& world, Id id) {
    int count = 0;
    for (auto above = id; above; above = world.parent(above)) count++;
    return count;
}

// How many levels an object and everything under it take up. A row at a time, so that it doesn't recurse.
static int height(const World& world, Id id) {
    int levels = 0;
    for (std::vector<Id> row{id}; !row.empty(); levels++) {
        std::vector<Id> below;
        for (auto each : row) {
            auto under = world.children(each);
            below.insert(below.end(), under.begin(), under.end());
        }
        row = std::move(below);
    }
    return levels;
}

World::World(const Schema& schema) : schema(schema), store(std::make_unique<Store>()) {}

World::~World() = default;

Result<Ok> World::create(Id id, std::string name, Id parent) {
    if (has(id)) return Error{"taken", "id", "An object already has that ID. Make a new one.", "", id.text()};
    if (parent && !has(parent)) return noObject(parent, "parent");
    if (level(*this, parent) >= depthLimit) return tooDeep(parent);

    auto entity = ecs_new(store->ecs);
    ecs_set_id(store->ecs, entity, store->identity, sizeof(Id), &id);
    if (parent) ecs_add_pair(store->ecs, entity, EcsChildOf, store->objects.at(parent).entity);
    store->objects.emplace(id, Object{entity, std::move(name)});
    return Ok{};
}

bool World::has(Id id) const { return store->objects.contains(id); }

std::vector<Id> World::destroy(Id id) {
    auto entity = store->objects.at(id).entity;

    // A list still to visit rather than recursion, so that a deep tree can't run out of stack here.
    std::vector<Id> gone{id};
    for (size_t each = 0; each < gone.size(); each++) {
        auto under = children(gone[each]);
        gone.insert(gone.end(), under.begin(), under.end());
    }

    // flecs deletes whatever is a child of a deleted entity.
    ecs_delete(store->ecs, entity);
    for (auto each : gone) store->objects.erase(each);
    std::ranges::sort(gone);
    return gone;
}

std::string World::name(Id id) const { return store->objects.at(id).name; }

void World::rename(Id id, std::string name) { store->objects.at(id).name = std::move(name); }

Id World::parent(Id id) const { return store->parent(store->objects.at(id).entity); }

Result<Ok> World::reparent(Id id, Id parent) {
    if (!has(id)) return noObject(id);
    if (parent && !has(parent)) return noObject(parent, "parent");
    for (auto above = parent; above; above = this->parent(above))
        if (above == id) return Error{"cycle", "parent", "An object can't go under itself or anything below it.", "", parent.text()};
    if (level(*this, parent) + height(*this, id) > depthLimit) return tooDeep(parent);

    auto entity = store->objects.at(id).entity;
    if (parent)
        ecs_add_pair(store->ecs, entity, EcsChildOf, store->objects.at(parent).entity);
    else
        ecs_remove_pair(store->ecs, entity, EcsChildOf, EcsWildcard);
    return Ok{};
}

Result<Ok> World::add(Id id, std::string_view component) {
    auto found = store->objects.find(id);
    if (found == store->objects.end()) return noObject(id);
    auto known = schema.find(component);
    if (!known) return noComponent(std::string(component));
    auto entity = found->second.entity;
    if (store->held(entity, component))
        return Error{"taken", known->name, "The object already has that component. Set its fields instead.", "", id.text()};

    ecs_add_id(store->ecs, entity, store->handle(*known));
    return Ok{};
}

Result<Ok> World::remove(Id id, std::string_view component) {
    auto found = store->objects.find(id);
    if (found == store->objects.end()) return noObject(id);
    if (!schema.find(component)) return noComponent(std::string(component));
    auto held = store->held(found->second.entity, component);
    if (!held) return notHeld(id, std::string(component));

    ecs_remove_id(store->ecs, found->second.entity, held);
    return Ok{};
}

std::vector<std::string> World::components(Id id) const {
    auto entity = store->objects.at(id).entity;
    std::vector<std::string> names;
    for (const auto& [name, known] : store->registered)
        if (ecs_has_id(store->ecs, entity, known.handle)) names.push_back(name);
    return names;
}

// The component's memory on this object, or null.
void* World::memory(Id id, const Component* component) const {
    auto found = store->objects.find(id);
    if (!component || found == store->objects.end()) return nullptr;
    auto held = store->held(found->second.entity, component->name);
    return held ? ecs_get_mut_id(store->ecs, found->second.entity, held) : nullptr;
}

// What holding<T> asks. Nothing for a component that no object has been given.
std::vector<Id> World::holding(const Component* component) const {
    std::vector<Id> found;
    if (!component) {
        return found;
    }

    auto known = store->registered.find(component->name);
    if (known == store->registered.end()) {
        return found;
    }

    auto matches = ecs_each_id(store->ecs, known->second.handle);
    while (ecs_each_next(&matches)) {
        for (int32_t each = 0; each < matches.count; each++) {
            found.push_back(store->id(matches.entities[each]));
        }
    }

    std::ranges::sort(found);
    return found;
}

Result<Json> World::get(Id id, std::string_view component, std::string_view field) const {
    if (!has(id)) return noObject(id);
    auto path = std::string(component) + "." + std::string(field);
    auto known = schema.find(component);
    auto wanted = known ? known->field(field) : nullptr;
    if (!wanted) return noComponent(path);
    auto at = memory(id, known);
    if (!at) return notHeld(id, path);
    return wanted->read(at);
}

Result<Ok> World::set(Id id, std::string_view component, std::string_view field, const Json& checked) {
    if (!has(id)) return noObject(id);
    auto path = std::string(component) + "." + std::string(field);
    auto known = schema.find(component);
    auto wanted = known ? known->field(field) : nullptr;
    if (!wanted) return noComponent(path);
    auto at = memory(id, known);
    if (!at) return notHeld(id, path);
    wanted->write(at, checked);
    return Ok{};
}

std::vector<Id> World::all() const {
    std::vector<Id> every;
    every.reserve(store->objects.size());
    for (const auto& [id, object] : store->objects) every.push_back(id);
    return every;
}

std::vector<Id> World::children(Id id) const {
    std::vector<Id> under;
    auto found = ecs_children(store->ecs, store->objects.at(id).entity);
    while (ecs_children_next(&found))
        for (int32_t each = 0; each < found.count; each++) under.push_back(store->id(found.entities[each]));
    std::ranges::sort(under);
    return under;
}

size_t World::count() const { return store->objects.size(); }


// One object's values, taken apart from the world.
Copy World::copy(Id id) const { return store->copy(id, store->objects.at(id)); }


// Every object's values, in ID order.
std::vector<Copy> World::copy() const {
    std::vector<Copy> every;
    every.reserve(store->objects.size());

    for (const auto& [id, object] : store->objects) {
        every.push_back(store->copy(id, object));
    }

    return every;
}


void World::attach(Id id, Origin origin) { store->objects.at(id).origin = std::move(origin); }

const Origin* World::origin(Id id) const {
    const auto& held = store->objects.at(id).origin;
    return held ? &*held : nullptr;
}

bool World::inner(Id id) const {
    auto made = origin(id);
    return made && made->instance != id;
}

// JSON has no NaN or infinity and write throws on them, so they're hashed as text. A number field never holds text.
static Json writable(const Json& value) {
    if (value.isList()) {
        Json::List list;
        for (const auto& item : value.asList()) list.push_back(writable(item));
        return list;
    }
    if (!value.isNumber() || std::isfinite(value.asNumber())) return value;
    if (std::isnan(value.asNumber())) return "nan";
    return value.asNumber() > 0 ? "inf" : "-inf";
}

uint64_t hash(const World& world) { return hash(world.copy()); }


// Gives the number for these objects, which have to be in ID order.
uint64_t hash(const std::vector<Copy>& objects) {
    std::string every;

    for (const auto& object : objects) {
        // The map an object's file would hold, except that defaults are written too.
        Json file;
        file["id"] = object.id.text();
        file["name"] = object.name;
        if (object.parent) {
            file["parent"] = object.parent.text();
        }

        for (const auto& [component, held] : object.components) {
            auto& values = file[component->name] = Json::Map();
            for (const auto& field : component->fields) {
                values[field.name] = writable(field.read(held.get()));
            }
        }

        every += write(file);
    }

    return fnv(every);
}

} // namespace orrery
