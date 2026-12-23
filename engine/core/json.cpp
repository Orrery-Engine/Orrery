#include "core/json.h"

#include <yyjson.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <memory>
#include <stdexcept>

namespace orrery {

// In bytes. An object file is far smaller, and this stops a wrong file from filling the hub's memory.
constexpr size_t textLimit = 8 * 1024 * 1024;
// The sizes a double is written in plain digits, from the first up to the second. People edit these files by hand, and outside
// this range the zeros run long enough that an exponent is easier to read.
constexpr double plainFrom = 1e-7, plainBelow = 1e21;

// yyjson reads the buffer in place: its strings and numbers point into it, and how far in says where they were written.
// It also changes the buffer as it goes, so lines are counted in the text as it arrived.
struct Source {
    std::string_view text;
    std::string buffer;

    Error refuse(const char* code, const char* place, const std::string& why) const {
        auto line = 1 + std::count(text.begin(), text.begin() + (place - buffer.data()), '\n');
        return {code, "", "line " + std::to_string(line) + ": " + why, "", ""};
    }
};

// yyjson has checked the grammar, so from_chars reads the whole number and can only fail on its size.
static Result<Json> number(std::string_view written, const Source& source) {
    auto end = written.data() + written.size();

    // A fraction, an exponent, NaN and Infinity each have one of these. Anything else is an integer.
    if (written.find_first_of(".eEnN") == std::string_view::npos) {
        int64_t whole = 0;
        if (std::from_chars(written.data(), end, whole).ec != std::errc())
            return source.refuse("range", written.data(), std::string(written) + " doesn't fit in a 64-bit integer.");
        return Json(whole);
    }

    double real = 0;
    auto failed = std::from_chars(written.data(), end, real).ec != std::errc();
    if (failed || !std::isfinite(real))
        return source.refuse("range", written.data(), std::string(written) + " is outside what a number can hold.");
    return Json(real);
}

// Recurses once for each list or map inside another. cmake/deps.cmake limits how many yyjson lets through.
static Result<Json> convert(yyjson_val* value, const Source& source) {
    switch (yyjson_get_type(value)) {
    case YYJSON_TYPE_NULL:
        return Json();
    case YYJSON_TYPE_BOOL:
        return Json(yyjson_get_bool(value));
    case YYJSON_TYPE_STR:
        return Json(std::string(yyjson_get_str(value), yyjson_get_len(value)));
    case YYJSON_TYPE_RAW:
        return number({yyjson_get_raw(value), yyjson_get_len(value)}, source);
    case YYJSON_TYPE_ARR: {
        Json::List list;
        auto items = yyjson_arr_iter_with(value);
        while (auto item = yyjson_arr_iter_next(&items)) {
            auto converted = convert(item, source);
            if (!converted.ok()) return converted.error();
            list.push_back(std::move(converted.value()));
        }
        return Json(std::move(list));
    }
    default: {
        Json::Map map;
        auto keys = yyjson_obj_iter_with(value);
        while (auto key = yyjson_obj_iter_next(&keys)) {
            // yyjson keeps every copy of a repeated key, so finding one is up to us.
            auto [entry, added] = map.try_emplace(std::string(yyjson_get_str(key), yyjson_get_len(key)));
            if (!added) return source.refuse("invalid", yyjson_get_str(key), "\"" + entry->first + "\" is in this map twice. Keep one.");

            auto converted = convert(yyjson_obj_iter_get_val(key), source);
            if (!converted.ok()) return converted.error();
            entry->second = std::move(converted.value());
        }
        return Json(std::move(map));
    }
    }
}

Result<Json> parse(std::string_view text) {
    if (text.size() > textLimit) return Error{"invalid", "", "The text is over 8 MiB.", "", ""};

    // Reading in place needs spare bytes after the text.
    Source source{text, std::string(text) + std::string(YYJSON_PADDING_SIZE, '\0')};
    // Numbers come through as written, and NaN and Infinity with them, so that every one out of range is refused here with its line.
    auto flags = YYJSON_READ_INSITU | YYJSON_READ_ALLOW_BOM | YYJSON_READ_NUMBER_AS_RAW | YYJSON_READ_ALLOW_INF_AND_NAN;
    yyjson_read_err failure;
    std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> document(
        yyjson_read_opts(source.buffer.data(), text.size(), flags, nullptr, &failure), yyjson_doc_free);
    if (!document) return source.refuse("invalid", source.buffer.data() + failure.pos, failure.msg);

    return convert(yyjson_doc_get_root(document.get()), source);
}

static void quote(std::string_view text, std::string& out) {
    // The characters that have a short escape, and in the same order the letter that follows each one's backslash.
    constexpr std::string_view special = "\"\\\b\f\n\r\t", letters = "\"\\bfnrt";
    constexpr std::string_view digits = "0123456789abcdef";

    out += '"';
    for (char character : text) {
        auto byte = static_cast<unsigned char>(character);
        if (auto found = special.find(character); found != std::string_view::npos)
            out += {'\\', letters[found]};
        else if (byte < 0x20)
            out += {'\\', 'u', '0', '0', digits[byte >> 4], digits[byte & 15]};
        else
            out += character;
    }
    out += '"';
}

static void decimal(double value, std::string& out) {
    if (!std::isfinite(value)) throw std::invalid_argument("JSON can't hold NaN or infinity");
    // Negative zero equals zero, so it has to write the same bytes.
    if (value == 0) value = 0;

    auto size = std::abs(value);
    bool plain = value == 0 || (size >= plainFrom && size < plainBelow);
    // Above 2^53, to_chars in plain digits prints the whole number exactly, which is more digits than reading it back needs.
    bool padded = plain && size >= 0x1p53;
    // Left to choose a form, to_chars takes whichever is shorter.
    auto format = plain && !padded ? std::chars_format::fixed : std::chars_format::scientific;

    // The longest either form gets here is under 32 characters.
    char digits[32];
    std::string_view written(digits, std::to_chars(digits, digits + sizeof digits, value, format).ptr);
    if (!padded) {
        out += written;
        // Without a point in plain digits it would be read back as an integer.
        if (plain && written.find('.') == std::string_view::npos) out += ".0";
        return;
    }

    // The exponent form, such as -1.25e+20, has the fewest digits. They're kept and the zeros written out.
    auto mark = written.find('e');
    int exponent = 0;
    std::from_chars(written.data() + mark + 2, written.data() + written.size(), exponent);
    auto start = out.size();
    out += written.substr(0, mark);
    if (auto point = out.find('.', start); point != std::string::npos) out.erase(point, 1);
    // A sign, then one digit more than the exponent.
    out.append(start + (value < 0) + exponent + 1 - out.size(), '0');
    out += ".0";
}

static void append(const Json& value, size_t indent, std::string& out) {
    if (value.isNull()) {
        out += "null";
    } else if (value.isBool()) {
        out += value.asBool() ? "true" : "false";
    } else if (value.isInt()) {
        out += std::to_string(value.asInt());
    } else if (value.isNumber()) {
        decimal(value.asNumber(), out);
    } else if (value.isText()) {
        quote(value.asText(), out);
    } else if (value.isList()) {
        const auto& list = value.asList();
        // A list of numbers, such as a position, is one property and stays on one line.
        bool row = std::ranges::all_of(list, &Json::isNumber);

        out += '[';
        for (size_t each = 0; each < list.size(); each++) {
            if (each) out += row ? ", " : ",";
            if (!row) out += '\n' + std::string(indent + 2, ' ');
            append(list[each], indent + 2, out);
        }
        if (!row) out += '\n' + std::string(indent, ' ');
        out += ']';
    } else {
        const auto& map = value.asMap();
        out += '{';
        const char* comma = "";
        for (const auto& [key, entry] : map) {
            out += comma;
            out += '\n' + std::string(indent + 2, ' ');
            quote(key, out);
            out += ": ";
            append(entry, indent + 2, out);
            comma = ",";
        }
        if (!map.empty()) out += '\n' + std::string(indent, ' ');
        out += '}';
    }
}

std::string write(const Json& value) {
    std::string out;
    append(value, 0, out);
    out += '\n';
    return out;
}

} // namespace orrery
