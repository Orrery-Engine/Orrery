#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <typeindex>
#include <vector>

namespace orrery {

// In levels, counting an object at the top as one. flecs is built for 128, and somewhere past 3000 it overflows the stack.
inline constexpr int depthLimit = 100;

// One scene's objects, stored in flecs. The schema has to outlive the world, and components can still be added to it.
// create and reparent refuse with range whatever would put an object more than depthLimit levels deep.
// name, rename, parent, components, children and destroy throw for an ID that isn't here. Ask has() first.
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
    // is good only until the next create, destroy, reparent, add or remove on this world.
    template <class T> T* edit(Id id) { return static_cast<T*>(memory(id, schema.find(typeid(T)))); }

    std::vector<Id> all() const;           // sorted by ID
    std::vector<Id> children(Id id) const; // sorted by ID
    size_t count() const;

private:
    void* memory(Id id, const Component* component) const;

    struct Store; // keeps flecs.h, which is very large, out of everything that includes this
    std::unique_ptr<Store> store;
};

// Over every object in ID order. Worlds holding the same objects give the same number, and it never throws on what memory holds.
uint64_t hash(const World& world);

} // namespace orrery
