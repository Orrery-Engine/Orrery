#include "link/link.h"

#include "core/hash.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/server.h"
#include "link/ask.h"
#include "project/files.h"

#include <doctest/doctest.h>
#include <httplib.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

using orrery::Change;
using orrery::Hub;
using orrery::Id;
using orrery::Json;
using orrery::Link;
using orrery::Reach;
namespace files = std::filesystem;

namespace {

const std::string token = "these-words-stand-in-for-a-token";
const std::string another = "these-words-stand-in-for-another";
const std::string door = "e_ddykaf3a78p6", lamp = "e_kk91haf11gg0";
const Id scene = Id::parse("s_8xshnvnfwaxp").value();

// A project of its own with a hub over it and a server over that.
struct Followable {
    files::path folder = files::temp_directory_path() / ("orrery link " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;
    std::unique_ptr<Hub> hub;
    std::unique_ptr<orrery::Server> server;
    int port = 0;

    Followable() {
        orrery::builtin(schema);
        files::remove_all(folder);
        auto sample = files::path(__FILE__).parent_path().parent_path().parent_path() / "samples" / "minimal";
        files::copy(sample, folder, files::copy_options::recursive);
        serve(token);
    }
    ~Followable() {
        stop();
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // After a stop, this is the hub started again, on the port it had.
    void serve(const std::string& with) {
        hub = std::move(Hub::open(folder, schema, migrations).value());
        server = std::make_unique<orrery::Server>(*hub, with);
        port = server->listen(port).value();
    }
    void stop() {
        server.reset();
        hub.reset();
    }

    Json send(const std::string& maker, const std::string& method, const std::string& params) const {
        return orrery::ask(port, token, {method, orrery::parse(params).value(), maker}).value();
    }
};

// Another program that answers on a port as a test tells it to.
struct Impostor {
    httplib::Server http;
    int port = http.bind_to_any_port("127.0.0.1");
    std::thread listener;
    explicit Impostor(httplib::Server::Handler answer) {
        http.Post("/rpc", std::move(answer));
        listener = std::thread([this] { http.listen_after_bind(); });
        http.wait_until_ready();
    }
    ~Impostor() {
        http.stop();
        listener.join();
    }
};

struct Taken {
    std::vector<Change> changes;
    std::optional<orrery::Error> lost;
};

// Takes until there are this many changes or the link is lost, and gives up after this many seconds.
Taken gather(Link& link, size_t wanted = SIZE_MAX, double patience = 10) {
    Taken taken;
    const auto deadline = orrery::platform::now() + patience;
    while (taken.changes.size() < wanted && orrery::platform::now() < deadline) {
        auto got = link.take();
        if (!got.ok()) {
            taken.lost = got.error();
            break;
        }
        for (auto& change : got.value()) taken.changes.push_back(std::move(change));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return taken;
}

// Waits until an impostor has been asked this many times, and gives up after ten seconds.
void await(const std::atomic<int>& asked, int times) {
    const auto deadline = orrery::platform::now() + 10;
    while (asked < times && orrery::platform::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    REQUIRE(asked >= times);
}

std::string setting(const std::string& id, const std::string& path, const std::string& value) {
    return "{\"id\": \"" + id + "\", \"path\": \"" + path + "\", \"value\": " + value + "}";
}

const std::string twoChanges = R"({"jsonrpc":"2.0","id":1,"result":{"seq":2,"changes":[
    {"seq":1,"maker":"remy","method":"object.set","params":{},"scene":"s_8xshnvnfwaxp"},
    {"seq":2,"maker":"kit","method":"object.set","params":{},"scene":"s_8xshnvnfwaxp"}]}})";

} // namespace

TEST_CASE_FIXTURE(Followable, "two makers' changes arrive once each, in order and whole") {
    Link link(port, token, 0, "remy.run");
    send("remy", "object.set", setting(lamp, "light.lumens", "450"));
    send("kit", "object.set", setting(door, "name", "\"Hatch\""));
    send("remy", "object.set", setting(lamp, "name", "\"Lantern\""));

    auto taken = gather(link, 3);
    REQUIRE(taken.changes.size() == 3);
    for (uint64_t each = 0; each < 3; each++) {
        CHECK(taken.changes[each].seq == each + 1);
        CHECK(taken.changes[each].method == "object.set");
        CHECK(taken.changes[each].scene == scene);
    }
    CHECK(taken.changes[0].maker == "remy");
    CHECK(taken.changes[1].maker == "kit");
    CHECK(taken.changes[0].params == orrery::parse(setting(lamp, "light.lumens", "450")).value());
    CHECK(taken.changes[1].params == orrery::parse(setting(door, "name", "\"Hatch\"")).value());
    CHECK(link.take().value().empty());
}

TEST_CASE_FIXTURE(Followable, "a change arrives with when it was made and what it took") {
    Link link(port, token, 0, "remy.run");
    send("remy", "object.set", setting(lamp, "light.lumens", "450"));
    send("kit", "object.set", setting(lamp, "light.lumens", "500"));
    const Json said = send("sam", "changes", "{\"since\": 0}");

    auto taken = gather(link, 2);
    REQUIRE(taken.changes.size() == 2);
    for (size_t each = 0; each < 2; each++) {
        CHECK(taken.changes[each].at > 0);
        CHECK(taken.changes[each].at == said["changes"][each]["at"].asNumber());
    }
    CHECK(taken.changes[0].replaced.isNull());

    const Json& took = taken.changes[1].replaced;
    REQUIRE(took.asList().size() == 1);
    CHECK(took[0]["by"] == Json("remy"));
    CHECK(took[0]["object"] == Json(lamp));
    CHECK(took[0]["path"] == Json("light.lumens"));
    CHECK(took[0]["value"].asNumber() == 450);
}

TEST_CASE_FIXTURE(Followable, "start gives a scene as the hub holds it, with the seq that's true at") {
    send("remy", "object.set", setting(lamp, "light.lumens", "450"));

    auto got = orrery::start(port, token, "remy.run", "Room");

    REQUIRE(got.ok());
    CHECK(got.value().scene == scene);
    CHECK(got.value().seq == 1);
    CHECK(got.value().hash == orrery::hex(hub->hash(scene)));
    orrery::World world{schema};
    REQUIRE(orrery::fill(world, got.value().objects, migrations).ok());
    CHECK(orrery::hex(orrery::hash(world)) == got.value().hash);
}

TEST_CASE_FIXTURE(Followable, "start gives back the hub's refusal as the hub gave it") {
    auto got = orrery::start(port, token, "remy.run", "Nowhere");
    auto told = orrery::ask(port, token, {"scene.read", Json::Map{{"scene", "Nowhere"}}, "remy.run"});

    REQUIRE_FALSE(got.ok());
    REQUIRE_FALSE(told.ok());
    CHECK(got.error().code == told.error().code);
    CHECK(got.error().path == "scene");
    CHECK(got.error().detail == told.error().detail);
}

TEST_CASE("reach says what a change means to somebody holding a scene") {
    const Id other = Id::parse("s_000000000001").value();
    const Id nowhere;
    const Json placing = Json::Map{{"prefab", "p_000000000001"}};
    const auto means = [](const std::string& method, Id in, Json params = Json::Map()) {
        return orrery::reach({1, "kit", method, std::move(params), in}, scene);
    };

    CHECK(means("object.set", scene) == Reach::world);
    CHECK(means("object.create", scene) == Reach::world);
    CHECK(means("object.create", scene, placing) == Reach::restart);
    CHECK(means("prefab.create", scene) == Reach::restart);

    CHECK(means("object.set", other) == Reach::elsewhere);
    CHECK(means("object.create", other, placing) == Reach::elsewhere);
    CHECK(means("prefab.create", other) == Reach::elsewhere);
    // An edit to a prefab's file is logged with no scene.
    CHECK(means("prefab.create", nowhere) == Reach::elsewhere);
    CHECK(means("scene.create", scene) == Reach::elsewhere);
    for (const char* method : {"asset.add", "asset.remove", "asset.changed"}) {
        CHECK(means(method, scene) == Reach::elsewhere);
    }
}

TEST_CASE_FIXTURE(Followable, "undoing a delete arrives as a change for each object it brings back") {
    send("remy", "object.create", "{\"name\": \"Handle\", \"parent\": \"" + door + "\"}");
    send("remy", "object.delete", "{\"id\": \"" + door + "\"}");
    Link link(port, token, 2, "remy.run");
    send("remy", "undo", "{}");

    auto taken = gather(link, 2);
    REQUIRE(taken.changes.size() == 2);
    for (uint64_t each = 0; each < 2; each++) {
        CHECK(taken.changes[each].seq == each + 3);
        CHECK(taken.changes[each].method == "object.create");
        CHECK(taken.changes[each].scene == scene);
    }
}

TEST_CASE_FIXTURE(Followable, "take comes back at once while nothing is happening") {
    Link link(port, token, 0, "remy.run");
    const auto start = orrery::platform::now();
    for (int each = 0; each < 100; each++) CHECK(link.take().value().empty());
    CHECK(orrery::platform::now() - start < 0.1);
}

TEST_CASE_FIXTURE(Followable, "a hub started again on the port leaves the link saying its token is stale") {
    Link link(port, token, 0, "remy.run");
    send("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(gather(link, 1).changes.size() == 1);

    stop();
    serve(another);
    auto taken = gather(link);
    CHECK(taken.changes.empty());
    REQUIRE(taken.lost);
    CHECK(taken.lost->code == "stale");
    CHECK(taken.lost->path == "token");
    CHECK(link.take().error().code == "stale");
}

TEST_CASE_FIXTURE(Followable, "a hub that goes away leaves the link saying there's no hub") {
    Link link(port, token, 0, "remy.run");
    send("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(gather(link, 1).changes.size() == 1);

    stop();
    auto taken = gather(link);
    CHECK(taken.changes.empty());
    REQUIRE(taken.lost);
    CHECK(taken.lost->code == "notFound");
    CHECK(taken.lost->path == "hub");
    CHECK(link.take().error().code == "notFound");
}

TEST_CASE("changes that arrived before the hub was lost come out ahead of the error") {
    std::atomic<int> asked = 0;
    Impostor hub([&asked](const httplib::Request&, httplib::Response& response) {
        if (++asked == 1)
            response.set_content(twoChanges, "application/json");
        else
            response.status = httplib::StatusCode::Unauthorized_401;
    });
    Link link(hub.port, token, 0, "remy.run");
    // The second call comes after the first answer is on the list, and is the one that loses the link.
    await(asked, 2);

    auto taken = gather(link);
    REQUIRE(taken.changes.size() == 2);
    CHECK(taken.changes[1].seq == 2);
    REQUIRE(taken.lost);
    CHECK(taken.lost->code == "stale");
}

TEST_CASE("a link told the hub is busy asks again and carries on") {
    std::atomic<int> asked = 0;
    Impostor hub([&asked](const httplib::Request&, httplib::Response& response) {
        response.set_content(++asked == 1 ? R"({"jsonrpc":"2.0","id":1,"error":{"data":{"code":"busy","path":"wait"}}})" : twoChanges,
                             "application/json");
    });
    Link link(hub.port, token, 0, "remy.run");
    auto taken = gather(link, 2);
    CHECK(taken.changes.size() >= 2);
    CHECK_FALSE(taken.lost);
}

TEST_CASE_FIXTURE(Followable, "a change reaches a link while others hold every waiting place") {
    send("remy", "object.set", setting(lamp, "light.lumens", "450"));
    const auto waitAfter = [this](uint64_t since, int wait) {
        return orrery::ask(port, token, {"changes", Json::Map{{"since", since}, {"wait", wait}}, "kit"});
    };
    const auto full = [&] {
        auto probe = waitAfter(1, 1);
        return !probe.ok() && probe.error().code == "busy";
    };

    // The hub lets sixteen wait. These ask from after the only change, so nothing ends their wait before the server stops.
    std::vector<std::future<void>> holders;
    for (int each = 0; each < 16; each++)
        holders.push_back(std::async(std::launch::async, [&] {
            // One that arrives while the test is looking can be turned away, and asks again.
            for (auto got = waitAfter(1, 30000); !got.ok() && got.error().code == "busy"; got = waitAfter(1, 30000)) {
            }
        }));
    const auto deadline = orrery::platform::now() + 10;
    while (!full() && orrery::platform::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(10));

    Link link(port, token, 0, "remy.run");
    auto taken = gather(link, 1);
    CHECK(taken.changes.size() == 1);
    CHECK_FALSE(taken.lost);
    CHECK(full());
    stop();
}

TEST_CASE_FIXTURE(Followable, "a link that starts ahead of the hub says since is stale") {
    Link link(port, token, 100, "remy.run");
    auto taken = gather(link);
    REQUIRE(taken.lost);
    CHECK(taken.lost->code == "stale");
    CHECK(taken.lost->path == "since");
}

TEST_CASE_FIXTURE(Followable, "a link from 0 hears every change once when one answer can't hold them") {
    // Five names of 2 MiB, where an answer holds three.
    const std::string name = "\"" + std::string(orrery::textLimit / 4, 'a') + "\"";
    for (int each = 0; each < 5; each++) send("remy", "object.set", setting(lamp, "name", name));

    Link link(port, token, 0, "remy.run");
    // A minute, as 10 MiB through a real hub took this test up to 9.5 s on a busy laptop, and gather
    // gives up after ten. It's only a limit, and a run ends as soon as the five are in.
    auto taken = gather(link, 5, 60);
    send("remy", "object.set", setting(lamp, "name", "\"Lantern\""));
    for (auto& change : gather(link, 1).changes) taken.changes.push_back(std::move(change));

    CHECK_FALSE(taken.lost);
    REQUIRE(taken.changes.size() == 6);
    for (uint64_t each = 0; each < 6; each++) CHECK(taken.changes[each].seq == each + 1);
}

TEST_CASE("an answer too big to read is reported as a lost link") {
    Impostor hub([](const httplib::Request&, httplib::Response& response) {
        response.set_content(std::string(orrery::textLimit + 1, ' '), "application/json");
    });
    Link link(hub.port, token, 0, "remy.run");
    auto taken = gather(link);
    CHECK(taken.changes.empty());
    REQUIRE(taken.lost);
    CHECK(taken.lost->code == "invalid");
    CHECK(taken.lost->path == "hub");
}

TEST_CASE("letting go of a link that's waiting takes under a second") {
    std::atomic<int> asked = 0;
    // Holds each call for as long as it asked to wait, as a hub with nothing to report does.
    Impostor hub([&asked](const httplib::Request& request, httplib::Response& response) {
        const auto wait = orrery::parse(request.body).value()["params"]["wait"].asInt();
        asked++;
        std::this_thread::sleep_for(std::chrono::milliseconds(wait));
        response.set_content(R"({"jsonrpc":"2.0","id":1,"result":{"seq":0,"changes":[]}})", "application/json");
    });
    auto link = std::make_unique<Link>(hub.port, token, 0, "remy.run");
    await(asked, 1);
    const auto start = orrery::platform::now();
    link.reset();
    CHECK(orrery::platform::now() - start < 1);
}
