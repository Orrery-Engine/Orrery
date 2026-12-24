#pragma once

#include "core/error.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace orrery {

// A value as a file or a command holds it. Anything can be read from a const Json without checking first: what isn't there is null,
// and asking for the wrong kind gives that kind's empty value.
class Json {
public:
    using List = std::vector<Json>;
    using Map = std::map<std::string, Json>;

    Json() = default;
    Json(std::nullptr_t) {}
    // bool is caught here too. A constructor taking a plain bool would accept any pointer.
    template <std::integral T> Json(T value) {
        if constexpr (std::same_as<T, bool>)
            held = value;
        else
            held = static_cast<int64_t>(value);
    }
    Json(double value) : held(value) {}
    Json(const char* text) : held(std::string(text)) {}
    Json(std::string text) : held(std::move(text)) {}
    Json(List list) : held(std::move(list)) {}
    Json(Map map) : held(std::move(map)) {}

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(held); }
    bool isBool() const { return std::holds_alternative<bool>(held); }
    bool isInt() const { return std::holds_alternative<int64_t>(held); }
    bool isNumber() const { return isInt() || std::holds_alternative<double>(held); }
    bool isText() const { return std::holds_alternative<std::string>(held); }
    bool isList() const { return std::holds_alternative<List>(held); }
    bool isMap() const { return std::holds_alternative<Map>(held); }

    bool asBool() const { return as<bool>(); }
    int64_t asInt() const { return as<int64_t>(); }
    double asNumber() const { return isInt() ? static_cast<double>(asInt()) : as<double>(); }
    const std::string& asText() const { return as<std::string>(); }
    const List& asList() const { return as<List>(); }
    const Map& asMap() const { return as<Map>(); }

    bool has(const std::string& key) const { return asMap().contains(key); }

    const Json& operator[](const std::string& key) const {
        static const Json null;
        auto found = asMap().find(key);
        return found == asMap().end() ? null : found->second;
    }
    const Json& operator[](size_t index) const {
        static const Json null;
        return index < asList().size() ? asList()[index] : null;
    }

    // Writing is for code that knows what it holds, so the wrong kind throws. A null becomes a map, to build an answer key by key.
    Json& operator[](const std::string& key) {
        if (isNull()) held = Map();
        return std::get<Map>(held)[key];
    }
    Json& operator[](size_t index) { return std::get<List>(held).at(index); }
    // Takes the key out, if it's there. A null is left a null.
    void erase(const std::string& key) {
        if (!isNull()) std::get<Map>(held).erase(key);
    }

    // The kind counts, so 1 and 1.0 differ as their bytes do.
    bool operator==(const Json& other) const { return held == other.held; }

private:
    template <class T> const T& as() const {
        static const T empty{};
        auto value = std::get_if<T>(&held);
        return value ? *value : empty;
    }

    std::variant<std::nullptr_t, bool, int64_t, double, std::string, List, Map> held;
};

// In bytes. An object file is far smaller, and this stops a wrong file from filling the hub's memory.
inline constexpr size_t textLimit = 8 * 1024 * 1024;

// Strict JSON, with a byte order mark and CRLF allowed. An error about something in the text starts its detail with "line N: ".
Result<Json> parse(std::string_view text);

// The one way Orrery lays a value out, so that equal values give equal bytes. Throws on NaN and infinity, which JSON can't hold.
std::string write(const Json& value);

} // namespace orrery
