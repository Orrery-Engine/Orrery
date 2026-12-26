#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <typeindex>
#include <vector>

namespace orrery {

// In levels, counting an object at the top as one. flecs is built for 128, and somewhere past 3000 it overflows the stack.
inline constexpr int depthLimit = 100;

// Where an object came from, when a prefab made it.
struct Origin {
    Id prefab, instance, inner;             // instance is the object's own ID on the root
    std::map<std::string, Json> components; // what the prefab gave it, only the fields that differ from the default
};

// One object as it was when it was copied. It holds no pointer into the world, which can then change
// or go while somebody reads this. Only the schema has to outlive it. It doesn't say which prefab the
// object came from, so plain can be made from it and take can't.
struct Copy {
    // Unmakes a copied component and gives its memory back.
    struct Discard {
        const Component* component;

        void operator()(void* values) const;
    };

    // One component of the object.
    struct Part {
        const Component* component;
        std::unique_ptr<void, Discard> values; // the component's own struct
    };

    Id id, parent; // parent is empty at the top
    std::string name;
    std::vector<Part> components; // sorted by name
};


// One scene's objects, stored in flecs. The schema has to outlive the world, and components can still be added to it.
// create and reparent refuse with range whatever would put an object more than depthLimit levels deep.
// name, rename, parent, components, children, destroy, attach, origin, inner and copy of one object throw for an ID that
// isn't here. Ask has() first.
class World {
public:
    explicit World(const Schema& schema);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    const Schema& schema;

    Result<Ok> create(Id id, std::string name, Id parent = {});
    bool has(Id id) const;
    std::vector<Id> destroy(Id id); // the object and everything under it, sorted
    std::string name(Id id) const;
    void rename(Id id, std::string name);
    Id parent(Id id) const; // empty at the top
    Result<Ok> reparent(Id id, Id parent);
    Result<Ok> add(Id id, std::string_view component);
    Result<Ok> remove(Id id, std::string_view component);
    std::vector<std::string> components(Id id) const; // sorted
    Result<Json> get(Id id, std::string_view component, std::string_view field) const;
    Result<Ok> set(Id id, std::string_view component, std::string_view field, const Json& checked);

    // Typed access for systems, null when the object or the component is absent. The components move in memory, so the pointer
    // is good only until the next create, destroy, reparent, add or remove on this world. read is the
    // same for somebody who may not change what they're given.
    template <class T> T* edit(Id id) { return static_cast<T*>(memory(id, schema.find(typeid(T)))); }
    template <class T> const T* read(Id id) const { return static_cast<const T*>(memory(id, schema.find(typeid(T)))); }

    // The objects that hold a component, sorted by ID. The others aren't visited.
    template <class T> std::vector<Id> holding() const { return holding(schema.find(typeid(T))); }

    std::vector<Id> all() const;           // sorted by ID
    std::vector<Id> children(Id id) const; // sorted by ID
    size_t count() const;

    Copy copy(Id id) const;
    std::vector<Copy> copy() const; // every object, sorted by ID

    void attach(Id id, Origin origin);
    const Origin* origin(Id id) const; // null for an object no prefab made
    bool inner(Id id) const;           // made by a prefab, and not the instance's own object

private:
    void* memory(Id id, const Component* component) const;
    std::vector<Id> holding(const Component* component) const;

    struct Store; // keeps flecs.h, which is very large, out of everything that includes this
    std::unique_ptr<Store> store;
};

// Over every object in ID order. Worlds holding the same objects give the same number, and it never throws on what memory holds.
uint64_t hash(const World& world);

// The same number, from a copy of every object. They have to be in ID order, as World::copy gives them,
// or it's another number.
uint64_t hash(const std::vector<Copy>& objects);

} // namespace orrery
