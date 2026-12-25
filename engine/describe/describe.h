#pragma once

#include "core/id.h"
#include "core/json.h"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

namespace orrery {

// One field of a component. A value goes through check before write sees it, so write trusts what it's given.
struct Field {
    enum class Kind { boolean, integer, number, text, vec2, vec3, vec4, quat, colour, ref, choice };
    std::string name;
    Kind kind;
    Json fallback; // the default, already normalised
    std::optional<double> least, most;
    std::vector<std::string> choices;
    std::string note;
    Id::Kind target = Id::Kind::object;    // what a ref may point at
    std::string unit;                      // for whoever shows the value. Empty for a value with none
    std::function<Json(const void*)> read; // from a component in memory
    std::function<void(void*, const Json&)> write;
};

// Works out the kind, the default and the accessors from the member.
template <class T, class Member> Field field(std::string name, Member T::* member) {
    Field entry;
    entry.name = std::move(name);

    if constexpr (std::is_array_v<Member>) {
        constexpr size_t length = std::extent_v<Member>;
        static_assert(std::same_as<std::remove_extent_t<Member>, double> && length >= 2 && length <= 4,
                      "A component's array field has to be double[2], double[3] or double[4].");
        entry.kind = length == 2 ? Field::Kind::vec2 : length == 3 ? Field::Kind::vec3 : Field::Kind::vec4;
        entry.read = [member](const void* object) {
            const auto& numbers = static_cast<const T*>(object)->*member;
            return Json(Json::List(std::begin(numbers), std::end(numbers)));
        };
        entry.write = [member](void* object, const Json& value) {
            auto& numbers = static_cast<T*>(object)->*member;
            for (size_t each = 0; each < length; each++) numbers[each] = value[each].asNumber();
        };
    } else if constexpr (std::same_as<Member, Id>) {
        entry.kind = Field::Kind::ref;
        entry.read = [member](const void* object) {
            auto id = static_cast<const T*>(object)->*member;
            if (!id) return Json();
            // A system can leave any bits here, and text() has no letter for a kind that doesn't exist. Those read as the bare number.
            if (id.kind() > Id::Kind::asset) return Json(id.bits);
            return Json(id.text());
        };
        entry.write = [member](void* object, const Json& value) {
            static_cast<T*>(object)->*member = value.isNull() ? Id{} : Id::parse(value.asText()).value();
        };
    } else {
        static_assert(std::same_as<Member, bool> || std::same_as<Member, int> || std::same_as<Member, int64_t> ||
                          std::same_as<Member, double> || std::same_as<Member, std::string>,
                      "A component's field has to be bool, int, int64_t, double, std::string, Id or an array of 2 to 4 doubles.");
        if constexpr (std::same_as<Member, bool>)
            entry.kind = Field::Kind::boolean;
        else if constexpr (std::same_as<Member, double>)
            entry.kind = Field::Kind::number;
        else if constexpr (std::same_as<Member, std::string>)
            entry.kind = Field::Kind::text;
        else
            entry.kind = Field::Kind::integer;

        // check has to refuse what write would otherwise cut down.
        if constexpr (std::same_as<Member, int>) {
            entry.least = std::numeric_limits<int>::min();
            entry.most = std::numeric_limits<int>::max();
        }

        entry.read = [member](const void* object) { return Json(static_cast<const T*>(object)->*member); };
        entry.write = [member](void* object, const Json& value) {
            auto& slot = static_cast<T*>(object)->*member;
            if constexpr (std::same_as<Member, bool>)
                slot = value.asBool();
            else if constexpr (std::same_as<Member, double>)
                slot = value.asNumber();
            else if constexpr (std::same_as<Member, std::string>)
                slot = value.asText();
            else
                slot = static_cast<Member>(value.asInt());
        };
    }

    T blank{};
    entry.fallback = entry.read(&blank);
    return entry;
}

// An int that holds a place in the list. A value is the text at that place everywhere but in memory.
template <class T> Field choice(std::string name, int T::* member, std::vector<std::string> list) {
    Field entry = field(std::move(name), member);
    entry.kind = Field::Kind::choice;
    // These were the limits of the int.
    entry.least.reset();
    entry.most.reset();
    // A system can leave any int in memory. One that names no choice reads as the bare number, so that reading never fails.
    entry.read = [member, list](const void* object) {
        auto place = static_cast<const T*>(object)->*member;
        if (place < 0 || static_cast<size_t>(place) >= list.size()) return Json(place);
        return Json(list[static_cast<size_t>(place)]);
    };
    entry.write = [member, list](void* object, const Json& value) {
        auto found = std::ranges::find(list, value.asText());
        static_cast<T*>(object)->*member = static_cast<int>(found - list.begin());
    };
    T blank{};
    entry.fallback = list.at(static_cast<size_t>(blank.*member));
    entry.choices = std::move(list);
    return entry;
}

template <class T> Field colour(std::string name, double (T::*member)[3]) {
    Field entry = field(std::move(name), member);
    entry.kind = Field::Kind::colour;
    return entry;
}

template <class T> Field quat(std::string name, double (T::*member)[4]) {
    Field entry = field(std::move(name), member);
    entry.kind = Field::Kind::quat;
    return entry;
}

// A ref that takes an asset's ID and no other kind. Gives back the field.
template <class T> Field asset(std::string name, Id T::* member) {
    Field entry = field(std::move(name), member);
    entry.target = Id::Kind::asset;
    return entry;
}

// How a component's struct is made and unmade where the engine holds it only as bytes.
struct Lifetime {
    void (*construct)(void* at);
    void (*relocate)(void* to, void* from); // move-constructs into bare memory
    void (*assign)(void* to, void* from);   // move-assigns onto a live value
    void (*destroy)(void* at);
    void (*copy)(void* to, const void* from); // copy-constructs into bare memory
};

// The one description of a component.
struct Component {
    std::string name, note;
    int version = 1;
    size_t size = 0, align = 0;
    std::vector<Field> fields; // sorted by name
    std::type_index type = typeid(void);
    Lifetime lifetime{};

    const Field* field(std::string_view wanted) const;
};

// Every component the engine knows.
class Schema {
public:
    template <class T> void add(std::string name, std::string note, std::vector<Field> fields) {
        static_assert(std::copy_constructible<T>, "A component has to be copyable, as a world is copied to hash and save it.");

        Component component{std::move(name), std::move(note), 1, sizeof(T), alignof(T), std::move(fields), typeid(T)};
        component.lifetime.construct = [](void* at) { ::new (at) T{}; };
        component.lifetime.relocate = [](void* to, void* from) { ::new (to) T(std::move(*static_cast<T*>(from))); };
        component.lifetime.assign = [](void* to, void* from) { *static_cast<T*>(to) = std::move(*static_cast<T*>(from)); };
        component.lifetime.destroy = [](void* at) { static_cast<T*>(at)->~T(); };
        component.lifetime.copy = [](void* to, const void* from) { ::new (to) T(*static_cast<const T*>(from)); };
        add(std::move(component));
    }
    const Component* find(std::string_view name) const;
    const Component* find(std::type_index type) const; // the component made from this struct
    std::vector<const Component*> all() const;         // sorted by name

private:
    void add(Component component);

    // A map never moves what it holds, so a pointer from find stays good.
    std::map<std::string, Component, std::less<>> components;
};

// Gives the value as a component takes it, or says why not. The error's path is the field's name alone.
Result<Json> check(const Field& field, const Json& given);
Json describe(const Component& component);

} // namespace orrery
