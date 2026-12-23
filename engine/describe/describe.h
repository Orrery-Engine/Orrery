#pragma once

#include "core/id.h"
#include "core/json.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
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
            return id ? Json(id.text()) : Json();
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

// The one description of a component.
struct Component {
    std::string name, note;
    int version = 1;
    size_t size = 0, align = 0;
    std::vector<Field> fields; // sorted by name

    const Field* field(std::string_view wanted) const;
};

// Every component the engine knows.
class Schema {
public:
    template <class T> void add(std::string name, std::string note, std::vector<Field> fields) {
        add(Component{std::move(name), std::move(note), 1, sizeof(T), alignof(T), std::move(fields)});
    }
    const Component* find(std::string_view name) const;
    std::vector<const Component*> all() const; // sorted by name

private:
    void add(Component component);

    // A map never moves what it holds, so a pointer from find stays good.
    std::map<std::string, Component, std::less<>> components;
};

// Gives the value as a component takes it, or says why not. The error's path is the field's name alone.
Result<Json> check(const Field& field, const Json& given);
Json describe(const Component& component);

} // namespace orrery
