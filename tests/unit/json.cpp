#include "core/json.h"
#include "core/hash.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using orrery::Json;

const char* lamp = "{\n"
                   "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                   "  \"light\": {\n"
                   "    \"colour\": [1.0, 0.72, 0.4]\n"
                   "  },\n"
                   "  \"name\": \"Lamp\",\n"
                   "  \"parent\": \"e_2b8d1x0c9k3m\",\n"
                   "  \"transform\": {\n"
                   "    \"position\": [1.2, 0.0, 2.1]\n"
                   "  },\n"
                   "  \"v\": 1\n"
                   "}\n";

TEST_CASE("writing sorts the keys and puts one property on each line") {
    auto loose = orrery::parse(R"({"v":1,"transform":{"position":[1.2,0,2.1]},"name":"Lamp",
        "parent":"e_2b8d1x0c9k3m","light":{"colour":[1,0.72,0.4]},"id":"e_7f3k2m9q4d1x"})");
    // The vectors are read as doubles by Task 4. Here the integers stay integers.
    CHECK(orrery::write(orrery::parse(lamp).value()) == lamp);
    CHECK(loose.ok());

    auto& file = loose.value();
    auto& position = file["transform"]["position"];
    position[1] = position[1].asNumber();
    auto& colour = file["light"]["colour"];
    colour[0] = colour[0].asNumber();
    CHECK(orrery::write(file) == lamp);
}
TEST_CASE("a file saved with CRLF and a byte order mark still loads") {
    std::string windows = "\xEF\xBB\xBF{\r\n  \"v\": 1\r\n}\r\n";
    CHECK(orrery::write(orrery::parse(windows).value()) == "{\n  \"v\": 1\n}\n");
}
TEST_CASE("a comment or a trailing comma is refused with its line") {
    auto commented = orrery::parse("{\n  // lamp\n  \"v\": 1\n}\n");
    CHECK(commented.error().code == "invalid");
    CHECK(commented.error().detail.find("line 2") != std::string::npos);
    CHECK(orrery::parse("{\"v\": 1,}").error().code == "invalid");
    CHECK(orrery::parse("{\"v\": 1, \"v\": 2}").error().code == "invalid");
}
TEST_CASE("a number that is not finite is refused as out of range") {
    CHECK(orrery::parse("{\"x\": NaN}").error().code == "range");
    CHECK(orrery::parse("{\"x\": 1e999}").error().code == "range");
}
TEST_CASE("numbers keep their exact value and their kind") {
    CHECK(orrery::write(orrery::Json(1)) == "1\n");
    CHECK(orrery::write(orrery::Json(1.0)) == "1.0\n");
    CHECK(orrery::write(orrery::Json(0.1 + 0.2)) == "0.30000000000000004\n");
    CHECK(orrery::write(orrery::Json(-0.0)) == "0.0\n");
}
TEST_CASE("a name in any script comes back byte for byte") {
    std::string text = "{\n  \"name\": \"Lámpara 灯 🕯\"\n}\n";
    CHECK(orrery::write(orrery::parse(text).value()) == text);
}
TEST_CASE("text over eight mebibytes is refused") { CHECK(orrery::parse(std::string(8 * 1024 * 1024 + 1, ' ')).error().code == "invalid"); }
TEST_CASE("the hash of the same bytes is always the same") { CHECK(orrery::hex(orrery::fnv("")) == "cbf29ce484222325"); }

// Checks the code and that the detail starts with the line a person has to open.
static void refused(const std::string& text, const std::string& code, int line) {
    CAPTURE(text);
    auto parsed = orrery::parse(text);
    REQUIRE_FALSE(parsed.ok());
    CHECK(parsed.error().code == code);
    CAPTURE(parsed.error().detail);
    CHECK(parsed.error().detail.starts_with("line " + std::to_string(line) + ": "));
}

TEST_CASE("a duplicate key is refused with the line of the second one") {
    refused("{\n  \"v\": 1,\n  \"name\": \"a\",\n  \"v\": 2\n}\n", "invalid", 4);
    refused("{\n  \"light\": {\n    \"lumens\": 1,\n    \"lumens\": 2\n  }\n}\n", "invalid", 4);
    // \u0076 is another way to spell v.
    refused("{\n  \"v\": 1,\n  \"\\u0076\": 2\n}\n", "invalid", 3);
}

TEST_CASE("the line stays right after a byte order mark, CRLF and escapes") {
    refused("\xEF\xBB\xBF{\r\n  \"v\": 1,\r\n  \"v\": 2\r\n}\r\n", "invalid", 3);
    refused("{\r\n  \"a\": \"one\\ntwo\\n\\u0041\",\r\n  \"b\\n\": 1e999\r\n}\r\n", "range", 3);
    refused("{\n  \"a\\n\\n\": \"\\n\\n\\n\",\n  \"b\": [1, 2,\n  1e999]\n}\n", "range", 4);
}

TEST_CASE("a syntax error is refused with its line") {
    refused("{\n  \"v\": 1,\n}\n", "invalid", 2);
    refused("{\n  \"a\": [\n    1,\n  ]\n}\n", "invalid", 3);
    refused("{\n<<<<<<< HEAD\n  \"v\": 1\n}\n", "invalid", 2);
    refused("{\n  \"v\": 01\n}\n", "invalid", 2);
    refused("{\n  \"v\": 1\n}\n{}\n", "invalid", 4);
    refused("{\n  \"v\": \"a\nb\"\n}\n", "invalid", 2);
    refused("{\n  \"v\": \"\xC3\"\n}\n", "invalid", 2);
    refused("", "invalid", 1);
}

TEST_CASE("a number out of range is refused with its line") {
    refused("{\n  \"x\": 1e999\n}\n", "range", 2);
    refused("[\n  1,\n  -1e999\n]\n", "range", 3);
    refused("[\n  Infinity\n]\n", "range", 2);
    refused("[\n  -inf\n]\n", "range", 2);
    refused("\n\nNaN", "range", 3);
    // Too small for a double would otherwise come back as zero.
    refused("[\n  1e-999\n]\n", "range", 2);
}

TEST_CASE("an integer past 64 bits is refused and the last ones that fit are kept") {
    refused("{\n  \"v\": 9223372036854775808\n}\n", "range", 2);
    refused("{\n  \"v\": -9223372036854775809\n}\n", "range", 2);
    std::string ends = "[9223372036854775807, -9223372036854775808]\n";
    CHECK(orrery::write(orrery::parse(ends).value()) == ends);
}

TEST_CASE("sixty-four lists and maps deep is read and one more is refused") {
    std::string open(63, '['), close(63, ']');
    CHECK(orrery::parse(open + "{}" + close).ok());
    refused(open + "[\n{}]" + close, "invalid", 2);
    refused(std::string(8 * 1024 * 1024, '['), "invalid", 1);
}

TEST_CASE("text of exactly eight mebibytes is read") {
    std::string text(8 * 1024 * 1024, ' ');
    text[0] = '1';
    CHECK(orrery::parse(text).value() == Json(1));
}

TEST_CASE("control characters and quotes are escaped and survive a round trip") {
    std::string text("\"\\/\b\f\n\r\t\0\x01\x1f\x7f", 12);
    auto written = orrery::write(Json(text));
    CHECK(written == "\"\\\"\\\\/\\b\\f\\n\\r\\t\\u0000\\u0001\\u001f\x7f\"\n");
    CHECK(orrery::parse(written).value().asText() == text);

    std::string keys = "{\n  \"a\\nb\": 1,\n  \"q\\\"\": 2\n}\n";
    CHECK(orrery::write(orrery::parse(keys).value()) == keys);
}

TEST_CASE("keys are written in byte order") {
    auto parsed = orrery::parse(R"({"é":1,"a":2,"Z":3,"ab":4})").value();
    CHECK(orrery::write(parsed) == "{\n  \"Z\": 3,\n  \"a\": 2,\n  \"ab\": 4,\n  \"é\": 1\n}\n");
}

TEST_CASE("empty and nested lists and maps write as these bytes") {
    CHECK(orrery::write(orrery::parse("[]").value()) == "[]\n");
    CHECK(orrery::write(orrery::parse("{}").value()) == "{}\n");
    auto nested = orrery::parse(R"({"e":[],"m":{},"grid":[[1,2.5],[]],"mixed":[1,"a",null,true,false,{"b":[{}]}]})").value();
    CHECK(orrery::write(nested) == "{\n"
                                   "  \"e\": [],\n"
                                   "  \"grid\": [\n"
                                   "    [1, 2.5],\n"
                                   "    []\n"
                                   "  ],\n"
                                   "  \"m\": {},\n"
                                   "  \"mixed\": [\n"
                                   "    1,\n"
                                   "    \"a\",\n"
                                   "    null,\n"
                                   "    true,\n"
                                   "    false,\n"
                                   "    {\n"
                                   "      \"b\": [\n"
                                   "        {}\n"
                                   "      ]\n"
                                   "    }\n"
                                   "  ]\n"
                                   "}\n");
}

TEST_CASE("doubles at the extremes read back as the same double") {
    using limits = std::numeric_limits<double>;
    for (double number : {limits::max(), -limits::max(), limits::min(), limits::denorm_min(), 1e21, 100000.0, 800.0, 1e-7}) {
        auto written = orrery::write(Json(number));
        CAPTURE(written);
        auto read = orrery::parse(written).value();
        CHECK(read == Json(number));
        CHECK_FALSE(read.isInt());
    }
}

TEST_CASE("sizes from a ten millionth up to 1e21 are written in plain digits") {
    CHECK(orrery::write(Json(100000.0)) == "100000.0\n");
    CHECK(orrery::write(Json(800.0)) == "800.0\n");
    CHECK(orrery::write(Json(1e-7)) == "0.0000001\n");
    CHECK(orrery::write(Json(-1e-7)) == "-0.0000001\n");
    CHECK(orrery::write(Json(std::nextafter(1e-7, 1.0))) == "0.00000010000000000000001\n");
    CHECK(orrery::write(Json(std::nextafter(1e21, 0.0))) == "999999999999999900000.0\n");
    CHECK(orrery::write(Json(-std::nextafter(1e21, 0.0))) == "-999999999999999900000.0\n");
    CHECK(orrery::write(Json(1.2345678901234568e20)) == "123456789012345680000.0\n");
}

TEST_CASE("sizes outside that range are written with an exponent") {
    CHECK(orrery::write(Json(std::nextafter(1e-7, 0.0))) == "9.999999999999998e-08\n");
    CHECK(orrery::write(Json(-std::nextafter(1e-7, 0.0))) == "-9.999999999999998e-08\n");
    CHECK(orrery::write(Json(1e21)) == "1e+21\n");
    CHECK(orrery::write(Json(-1e21)) == "-1e+21\n");
    CHECK(orrery::write(Json(std::nextafter(1e21, 2e21))) == "1.0000000000000001e+21\n");
    // Plain digits and an exponent are the same length here, and to_chars left to itself would pick plain.
    CHECK(orrery::write(Json(1.2345678901234568e21)) == "1.2345678901234568e+21\n");
}

TEST_CASE("a number on either side of the switch reads back as the same double") {
    for (double edge : {1e-7, std::nextafter(1e-7, 0.0), 1e21, std::nextafter(1e21, 0.0), 1.2345678901234568e21}) {
        for (double number : {edge, -edge}) {
            auto written = orrery::write(Json(number));
            CAPTURE(written);
            auto read = orrery::parse(written).value();
            CHECK(read == Json(number));
            CHECK_FALSE(read.isInt());
        }
    }
}

TEST_CASE("a number that is not finite is never written") {
    CHECK_THROWS_AS(orrery::write(Json(std::numeric_limits<double>::quiet_NaN())), std::invalid_argument);
    CHECK_THROWS_AS(orrery::write(Json(std::numeric_limits<double>::infinity())), std::invalid_argument);
}

TEST_CASE("each C++ value becomes the kind you'd expect") {
    CHECK(Json("laser").isText());
    CHECK(Json(std::string("laser")).isText());
    CHECK(Json(1).isInt());
    CHECK(Json(size_t{7}).isInt());
    CHECK(Json(uint8_t{7}).isInt());
    CHECK(Json(1.5f).isNumber());
    CHECK_FALSE(Json(1.5f).isInt());
    CHECK(Json(true).isBool());
    CHECK(Json(nullptr).isNull());
    CHECK(Json().isNull());
    CHECK(Json(std::vector<Json>{}).isList());
    CHECK(Json(std::map<std::string, Json>{}).isMap());
}

TEST_CASE("values are equal only when kind and value both are") {
    CHECK(Json(1) == Json(1));
    CHECK(Json(1) != Json(1.0));
    CHECK(Json(1) != Json(true));
    CHECK(Json() == Json(nullptr));
    CHECK(orrery::parse(R"({"a":[1,"b"]})").value() == orrery::parse(R"({ "a" : [1, "b"] })").value());
    CHECK(orrery::parse(R"({"a":[1]})").value() != orrery::parse(R"({"a":[2]})").value());
}

TEST_CASE("reading what isn't there gives an empty value") {
    const Json params = orrery::parse(R"({"id":7,"list":[1]})").value();
    CHECK(params["gone"].isNull());
    CHECK(params["gone"]["further"][3].isNull());
    CHECK(params["id"]["field"].isNull());
    CHECK(params["id"][0].isNull());
    CHECK(params["list"][1].isNull());
    CHECK(params["id"].asText() == "");
    CHECK_FALSE(params["id"].asBool());
    CHECK(params["list"].asInt() == 0);
    CHECK(params["list"].asNumber() == 0);
    CHECK(params["id"].asList().empty());
    CHECK(params["id"].asMap().empty());
    CHECK(params["id"].asNumber() == 7.0);
    CHECK(params["id"].isNumber());
    CHECK(Json(2.5).asInt() == 0);
    CHECK(params.has("id"));
    CHECK_FALSE(params.has("gone"));
    CHECK_FALSE(params["id"].has("gone"));
    CHECK(params.asMap().size() == 2);
}

TEST_CASE("writing into a null value by key makes a map") {
    Json result;
    result["was"] = 800.0;
    result["by"]["maker"] = "remy";
    CHECK(orrery::write(result) == "{\n  \"by\": {\n    \"maker\": \"remy\"\n  },\n  \"was\": 800.0\n}\n");
}

TEST_CASE("writing into the wrong kind of value throws") {
    Json number(1), list(std::vector<Json>{1}), empty;
    CHECK_THROWS(number["a"]);
    CHECK_THROWS(list["a"]);
    CHECK_THROWS(list[1]);
    CHECK_THROWS(empty[0]);
    CHECK(number == Json(1));
}

TEST_CASE("the hash matches the published FNV-1a values") {
    CHECK(orrery::fnv("a") == 0xaf63dc4c8601ec8cu);
    CHECK(orrery::fnv("foobar") == 0x85944171f73967e8u);
    CHECK(orrery::hex(1) == "0000000000000001");
}

TEST_CASE("erasing takes one key out of a map and does nothing where there's none") {
    auto file = orrery::parse(R"({"color":1,"v":0})").value();
    file.erase("color");
    file.erase("gone");
    CHECK(orrery::write(file) == "{\n  \"v\": 0\n}\n");

    Json empty;
    empty.erase("color");
    CHECK(empty.isNull());
    CHECK_THROWS(Json(1).erase("color"));
}
