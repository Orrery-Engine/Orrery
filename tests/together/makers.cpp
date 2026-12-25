// Stage 0's pass mark: eight makers writing one scene at once through one hub, with every command
// answered and every value somebody lost told to them once. The hub's watcher is on, as it is in
// orrery-hub, and it mustn't take any of the hub's own saves for an edit by hand.

#include "../unit/desk.h"

#include "hub/server.h"
#include "hub/watch.h"

#include "core/platform.h"
#include "describe/builtin.h"
#include "link/ask.h"
#include "project/files.h"
#include "project/project.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <iterator>
#include <latch>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using orrery::Id;
using orrery::Json;
namespace files = std::filesystem;

namespace {

// The pass mark's own numbers.
constexpr int makerCount = 8;
constexpr int commandCount = 500; // each
constexpr int objectCount = 64;
constexpr int badEvery = 10; // one command in this many is one the hub has to refuse
constexpr int badCount = makerCount * commandCount / badEvery;
constexpr int appliedCount = makerCount * commandCount - badCount;

const std::string token = "these-words-stand-in-for-a-token";

// The longest the hub gets to take in an edit by hand. The watch waits 50 ms for a file to go
// still, and the rest is room for a busy machine.
constexpr std::chrono::milliseconds patience{5000};


// The sample's scene holding 64 lamps of our own, with a hub over it, and a watch and a server over
// that.
struct Crowd {
    files::path folder = files::temp_directory_path() / ("orrery makers " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;
    const Id scene = Id::parse("s_8xshnvnfwaxp").value();
    std::vector<std::string> objects;
    std::unique_ptr<orrery::Hub> hub;
    std::unique_ptr<orrery::Watch> watch;
    std::unique_ptr<orrery::Server> server;
    int port = 0;

    Crowd() {
        orrery::builtin(schema);
        files::remove_all(folder);
        auto sample = files::path(__FILE__).parent_path().parent_path().parent_path() / "samples" / "minimal";
        files::copy(sample, folder, files::copy_options::recursive);
        files::remove_all(folder / "scenes" / scene.text() / "objects");

        // Written as files before the hub opens, so that nobody has written any value yet.
        auto project = orrery::Project::open(folder).value();
        orrery::Random random = orrery::Random::fresh();
        for (int each = 0; each < objectCount; each++) {
            orrery::Record record;
            record.id = Id::make(Id::Kind::object, random);
            record.name = "Lamp " + std::to_string(each);
            record.components = {{"light", Json::Map{}}, {"transform", Json::Map{}}};
            record.version = migrations.latest("object");
            REQUIRE(project.save(scene, record).ok());
            objects.push_back(record.id.text());
        }

        hub = std::move(orrery::Hub::open(folder, schema, migrations).value());
        watch = std::move(orrery::Watch::open(*hub, folder).value());
        server = std::make_unique<orrery::Server>(*hub, token);
        port = server->listen().value();
    }

    ~Crowd() {
        server.reset();
        watch.reset();
        hub.reset();
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    orrery::Result<Json> send(const std::string& maker, const std::string& method, Json params = Json::Map{}) const {
        return orrery::ask(port, token, {method, std::move(params), maker});
    }

    // The hash of the scene as its files hold it.
    uint64_t reloaded() const {
        auto project = orrery::Project::open(folder).value();
        orrery::World world(schema);
        for (const auto& record : orrery::ordered(project.read(scene, schema, migrations).value())) {
            REQUIRE(orrery::put(world, record).ok());
        }
        return orrery::hash(world);
    }
};


// One object.set and what came back for it.
struct Sent {
    std::string maker, object, path;
    Json value;
    bool bad;
    orrery::Result<Json> answer;
};


std::string named(int maker) { return "m" + std::to_string(maker); }


// Sends one maker's commands, one after another. Every value it writes is one nobody else writes,
// so that a notice can't match the wrong command.
std::vector<Sent> work(const Crowd& crowd, int maker, std::latch& start) {
    // Position is written on the maker's own eighth of the objects, and colour on all the others.
    std::vector<std::string> own, others;
    for (int each = 0; each < objectCount; each++) {
        (each % makerCount == maker ? own : others).push_back(crowd.objects[each]);
    }

    std::vector<Sent> sent;
    int good = 0;
    start.arrive_and_wait();

    for (int count = 0; count < commandCount; count++) {
        std::string object = crowd.objects[0];
        std::string path = "light.lumens";
        Json value = -1.0;
        const bool bad = count % badEvery == badEvery - 1;

        // Good commands take turns: position, colour, and the lumens everybody fights over.
        if (!bad) {
            const int kind = good % 3, turn = good / 3;
            good++;
            if (kind == 0) {
                object = own[turn % own.size()];
                path = "transform.position";
                value = Json::List{double(maker), double(count), 0.5};
            } else if (kind == 1) {
                object = others[turn % others.size()];
                path = "light.colour";
                value = Json::List{(maker + 1) / 16.0, count / 512.0, 0.5};
            } else {
                value = maker * 1000 + count + 0.5;
            }
        }

        auto answer = crowd.send(named(maker), "object.set", Json::Map{{"id", object}, {"path", path}, {"value", value}});
        sent.push_back({named(maker), object, path, value, bad, std::move(answer)});
    }

    return sent;
}


// A notice and who was given it, on one line, so that two lists of them can be sorted and compared.
std::string told(const std::string& maker, const Json& notice) { return maker + " " + orrery::write(notice); }


// What's in one sorted list and not in the other, counting a repeat as often as it comes.
std::vector<std::string> without(const std::vector<std::string>& list, const std::vector<std::string>& other) {
    std::vector<std::string> left;
    std::ranges::set_difference(list, other, std::back_inserter(left));
    return left;
}

} // namespace


TEST_CASE_FIXTURE(Crowd, "eight makers edit one scene at once and every command is applied or reported back") {
    REQUIRE(hub->seq() == 0);

    // doctest isn't to be called from eight threads at once, so they only gather.
    std::latch start(makerCount);
    std::vector<std::future<std::vector<Sent>>> makers;
    for (int maker = 0; maker < makerCount; maker++) {
        makers.push_back(std::async(std::launch::async, [this, maker, &start] { return work(*this, maker, start); }));
    }

    std::vector<Sent> sent;
    for (auto& maker : makers) {
        for (auto& each : maker.get()) {
            sent.push_back(std::move(each));
        }
    }
    REQUIRE(sent.size() == makerCount * commandCount);

    // Every command got a result or a refusal, and only the bad ones were refused.
    std::map<int64_t, const Sent*> applied; // by seq, which is the order the hub put them in
    std::vector<std::string> received;      // every notice the hub handed out
    int refused = 0;
    for (const auto& each : sent) {
        CAPTURE(each.maker);
        CAPTURE(each.path);
        if (!each.answer.ok()) {
            const auto& error = each.answer.error();
            CAPTURE(error.detail);
            CHECK(each.bad);
            CHECK(error.code == "range");
            CHECK(error.path == "light.lumens");
            refused++;
            continue;
        }
        CHECK_FALSE(each.bad);
        const Json& result = each.answer.value();
        CHECK(applied.emplace(result["seq"].asInt(), &each).second);
        for (const auto& notice : result["notices"].asList()) {
            received.push_back(told(each.maker, notice));
        }
    }
    CHECK(refused == badCount);
    CHECK(hub->seq() == appliedCount);

    // The watch has been hearing the hub's own saves all along. An edit by hand marks the end of
    // them: once the hub has it, the watch has shown it was listening and is past what came before.
    // This goes ahead of the next REQUIRE, which would end the test without saying what came back.
    const std::string marked = objects.back();
    const auto file = folder / "scenes" / scene.text() / "objects" / (marked + ".json");
    Json edited = orrery::parse(slurp(file)).value();
    edited["name"] = "Renamed by hand";
    const uint64_t since = hub->seq();
    spill(file, orrery::write(edited));
    REQUIRE(send("reader", "changes", Json::Map{{"since", since}, {"wait", patience.count()}}).ok());

    auto logged = send("reader", "changes", Json::Map{{"since", 0}});
    REQUIRE(logged.ok());
    const auto& changes = logged.value()["changes"].asList();
    std::vector<std::string> mistaken; // the hub's own saves taken for edits, by object and path
    for (const auto& change : changes) {
        const Json& params = change["params"];
        const bool ours = params["id"] == Json(marked) && params["path"] == Json("name");
        if (change["maker"] == Json("outside") && !ours) {
            // Adding or removing a component has no path, so the method says what happened.
            const Json& what = params.has("path") ? params["path"] : change["method"];
            mistaken.push_back(params["id"].asText() + " " + what.asText());
        }
    }
    INFO("first save taken for an edit: ", mistaken.empty() ? "" : mistaken.front());
    CHECK(mistaken.size() == 0);
    CHECK(changes.size() == appliedCount + 1);
    CHECK(changes.back()["maker"] == Json("outside"));

    REQUIRE(applied.size() == appliedCount);
    CHECK(applied.begin()->first == 1);
    CHECK(applied.rbegin()->first == appliedCount);

    // A notice comes on whatever its maker is answered next, so some are still waiting.
    for (int maker = 0; maker < makerCount; maker++) {
        auto last = send(named(maker), "notices");
        REQUIRE(last.ok());
        for (const auto& notice : last.value()["notices"].asList()) {
            received.push_back(told(named(maker), notice));
        }
    }

    // Who lost what is worked out here from the order of the writes, and not from what the hub says
    // it replaced. No maker ever reads, so writing over another's value always takes it unseen.
    std::map<std::pair<std::string, std::string>, const Sent*> standing; // by object and path
    std::vector<std::string> expected;
    for (const auto& [seq, each] : applied) {
        CAPTURE(seq);
        const Json& result = each->answer.value();
        const Sent*& before = standing[{each->object, each->path}];
        if (before && before->maker != each->maker) {
            CHECK(result["replaced"] == Json(Json::Map{{"by", before->maker}, {"value", before->value}}));
            expected.push_back(told(before->maker, Json::Map{{"object", each->object},
                                                             {"path", each->path},
                                                             {"yours", before->value},
                                                             {"theirs", each->value},
                                                             {"by", each->maker},
                                                             {"seq", seq}}));
        } else {
            CHECK_FALSE(result.has("replaced"));
        }
        before = each;
    }

    // With no clash there would be nothing to match.
    REQUIRE_FALSE(expected.empty());
    std::ranges::sort(expected);
    std::ranges::sort(received);
    const auto missing = without(expected, received), extra = without(received, expected);
    INFO("first never told: ", missing.empty() ? "" : missing.front());
    INFO("first told and not lost: ", extra.empty() ? "" : extra.front());
    CHECK(missing.size() == 0);
    CHECK(extra.size() == 0);
    MESSAGE(expected.size(), " values were lost and ", received.size(), " notices came");

    // The value there now is the one written with the highest seq, on every object and path.
    std::map<std::string, Json> now;
    for (const auto& object : objects) {
        auto got = send("reader", "object.get", Json::Map{{"id", object}});
        REQUIRE(got.ok());
        now[object] = std::move(got.value());
    }
    for (const auto& [place, last] : standing) {
        const auto& [object, path] = place;
        const auto dot = path.find('.');
        CAPTURE(object);
        CAPTURE(path);
        CHECK(std::as_const(now[object])[path.substr(0, dot)][path.substr(dot + 1)] == last->value);
    }

    CHECK(reloaded() == hub->hash(scene));
}
