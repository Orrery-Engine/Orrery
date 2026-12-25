#include "describe/describe.h"

#include <algorithm>
#include <stdexcept>

namespace orrery {

// What an object file already uses as keys beside its components, and notices, where object.get puts a maker's.
constexpr std::string_view reserved[] = {"id", "name", "parent", "prefab", "overrides", "v", "notices"};
// The kinds as a description spells them, in the order of Field::Kind.
constexpr const char* kinds[] = {"boolean", "integer", "number", "text", "vec2", "vec3", "vec4", "quat", "colour", "ref", "choice"};
// What a ref points at, as a description and a refusal spell it, in the order of Id::Kind.
constexpr const char* targets[] = {"object", "scene", "prefab", "asset"};

const Field* Component::field(std::string_view wanted) const {
    auto found = std::ranges::find(fields, wanted, &Field::name);
    return found == fields.end() ? nullptr : &*found;
}

void Schema::add(Component component) {
    if (std::ranges::find(reserved, component.name) != std::end(reserved))
        throw std::logic_error("A component can't be called " + component.name + ", which object files already use.");
    if (components.contains(component.name)) throw std::logic_error("There is already a component called " + component.name + ".");
    // Typed access has only the struct to go on, so each struct is one component.
    if (auto taken = find(component.type)) throw std::logic_error(component.name + " is made from the same struct as " + taken->name + ".");

    std::ranges::sort(component.fields, {}, &Field::name);
    auto twice = std::ranges::adjacent_find(component.fields, {}, &Field::name);
    if (twice != component.fields.end()) throw std::logic_error(component.name + " has two fields called " + twice->name + ".");

    auto name = component.name;
    components.emplace(std::move(name), std::move(component));
}

const Component* Schema::find(std::string_view name) const {
    auto found = components.find(name);
    return found == components.end() ? nullptr : &found->second;
}

const Component* Schema::find(std::type_index type) const {
    for (const auto& [name, component] : components)
        if (component.type == type) return &component;
    return nullptr;
}

std::vector<const Component*> Schema::all() const {
    std::vector<const Component*> every;
    for (const auto& [name, component] : components) every.push_back(&component);
    return every;
}

// An integer field's bounds read as integers, in an error and in a description.
static Json bound(const Field& field, double limit) {
    if (field.kind == Field::Kind::integer) return Json(static_cast<int64_t>(limit));
    return Json(limit);
}

// A value the way an error quotes it, on the same line as the words around it.
static std::string quoted(const Json& value) {
    auto text = write(value);
    text.pop_back();
    return text;
}

// "point, spot or sun"
static std::string either(const std::vector<std::string>& choices) {
    std::string words;
    for (size_t each = 0; each < choices.size(); each++) {
        if (each) words += each + 1 == choices.size() ? " or " : ", ";
        words += choices[each];
    }
    return words;
}

Result<Json> check(const Field& field, const Json& given) {
    auto mismatch = [&](std::string want) {
        return Error{"mismatch", field.name, "That isn't the kind of value this field takes.", std::move(want), quoted(given)};
    };

    // How many numbers a list has to hold. It stays 0 for a field that takes one number.
    size_t length = 0;
    switch (field.kind) {
    case Field::Kind::boolean:
        if (!given.isBool()) return mismatch("true or false");
        return given;
    case Field::Kind::text:
        if (!given.isText()) return mismatch("text");
        return given;
    case Field::Kind::choice:
        if (!given.isText() || std::ranges::find(field.choices, given.asText()) == field.choices.end())
            return mismatch(either(field.choices));
        return given;
    case Field::Kind::ref: {
        if (given.isNull()) return given;
        if (!given.isText()) return mismatch("an ID or null");
        auto id = Id::parse(given.asText());
        if (!id.ok()) {
            auto error = id.error();
            error.path = field.name;
            return error;
        }
        if (id.value().kind() != field.target) {
            std::string word = targets[static_cast<size_t>(field.target)];
            auto article = word.front() == 'a' || word.front() == 'o' ? "an " : "a ";
            return mismatch(article + word + "'s ID");
        }
        return given;
    }
    case Field::Kind::integer:
        if (!given.isInt()) return mismatch("an integer with no decimal point");
        break;
    case Field::Kind::number:
        if (!given.isNumber()) return mismatch("a number");
        break;
    case Field::Kind::vec2:
        length = 2;
        break;
    case Field::Kind::vec3:
    case Field::Kind::colour:
        length = 3;
        break;
    case Field::Kind::vec4:
    case Field::Kind::quat:
        length = 4;
        break;
    }

    if (length && (given.asList().size() != length || !std::ranges::all_of(given.asList(), &Json::isNumber)))
        return mismatch("a list of " + std::to_string(length) + " numbers");

    auto numbers = length ? given.asList() : Json::List{given};
    for (const auto& number : numbers) {
        bool low = field.least && number.asNumber() < *field.least;
        bool high = field.most && number.asNumber() > *field.most;
        if (low || high) {
            auto want = (low ? "at least " : "at most ") + quoted(bound(field, low ? *field.least : *field.most));
            return Error{"range", field.name, "That's outside what this field allows.", want, quoted(given)};
        }
    }

    if (field.kind == Field::Kind::integer) return given;
    // 800 and 800.0 write different bytes, so a whole number given here becomes a double.
    for (auto& number : numbers) number = number.asNumber();
    if (length) return Json(std::move(numbers));
    return numbers.front();
}

Json describe(const Component& component) {
    Json fields{Json::Map()};
    for (const auto& field : component.fields) {
        auto& entry = fields[field.name];
        entry["kind"] = kinds[static_cast<size_t>(field.kind)];
        entry["default"] = field.fallback;
        if (field.least) entry["least"] = bound(field, *field.least);
        if (field.most) entry["most"] = bound(field, *field.most);
        if (!field.choices.empty()) entry["choices"] = Json::List(field.choices.begin(), field.choices.end());
        if (!field.note.empty()) entry["note"] = field.note;
        if (field.kind == Field::Kind::ref) entry["target"] = targets[static_cast<size_t>(field.target)];
        if (!field.unit.empty()) entry["unit"] = field.unit;
    }

    Json description;
    description["name"] = component.name;
    description["v"] = component.version;
    description["fields"] = std::move(fields);
    if (!component.note.empty()) description["note"] = component.note;
    return description;
}

} // namespace orrery
