// Runs orrery-run as somebody would, on copies of samples/minimal with some things that move. The build puts it in build/dev.

#include "core/hash.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/server.h"
#include "hub/workspace.h"
#include "link/ask.h"
#include "link/link.h"
#include "project/files.h"
#include "project/project.h"
#include "sim/replay.h"

#include <doctest/doctest.h>
#include <httplib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

using orrery::Hub;
using orrery::Id;
using orrery::Json;
namespace files = std::filesystem;

namespace {

const std::string token = "these-words-stand-in-for-a-token";
const std::string lamp = "e_kk91haf11gg0", door = "e_ddykaf3a78p6";
const Id scene = Id::parse("s_8xshnvnfwaxp").value();
const files::path root = files::path(__FILE__).parent_path().parent_path().parent_path();

// A prefab of a stand with a bulb inside it, and two places to put one.
const Id stand = Id::parse("p_000000000001").value();
const Id base = Id::parse("e_000000000001").value();
const Id bulb = Id::parse("e_000000000002").value();
const Id left = Id::parse("e_000000000003").value();
const Id right = Id::parse("e_000000000004").value();

// How many calls to changes a scripted hub answers with nothing before it hands its changes out.
constexpr int quietCalls = 3;
// How many calls after the one with the changes, all before the last tick, show that a run heard them. Each comes 50 ms after
// the last at the soonest, so ten are half a second, and the runner takes what its link holds at every tick. A change handed
// out one call later still has nine.
constexpr int laterCalls = 10;
// In ticks of a 60 Hz run, how long a linked run with a scripted hub is at first, and the longest it gets.
constexpr int firstTicks = 120, tickLimit = 1920;
// The eight who write while a runner joins, and how much each writes.
constexpr int writers = 8, setsEach = 200;

std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void spit(const files::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }

struct Ran {
    int exit = -1;
    Json out, err;           // what it printed at the end, null when it printed nothing
    std::vector<Json> lines; // what it printed on the way, one to a line
};

// A project of its own, with five wanderers and one thing that moves in a straight line.
struct Workspace {
    files::path folder = files::temp_directory_path() / ("orrery runner " + std::to_string(orrery::platform::pid()));
    std::string wanderer;

    Workspace() {
        files::remove_all(folder);
        files::copy(root / "samples" / "minimal", folder, files::copy_options::recursive);
        orrery::Migrations migrations;
        auto project = orrery::Project::open(folder).value();
        orrery::Random random(7);
        for (int each = 0; each < 6; each++) {
            orrery::Record record;
            record.id = Id::make(Id::Kind::object, random);
            record.name = "Mover";
            record.version = migrations.latest("object");
            record.components["transform"] = Json::Map();
            record.components["velocity"] = Json::Map();
            if (each == 0)
                record.components["velocity"] = Json::Map{{"linear", Json::List{1.0, 0.0, 0.0}}};
            else
                record.components["wander"] = Json::Map();
            if (each == 1) wanderer = record.id.text();
            REQUIRE(project.save(scene, record).ok());
        }
    }
    ~Workspace() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // Takes the movers out again, for a test that counts what a hub lists. A hub knows nothing of their components.
    void still() const {
        std::vector<files::path> movers;
        for (const auto& file : files::directory_iterator(folder / "scenes" / scene.text() / "objects")) {
            if (slurp(file.path()).find("\"velocity\"") != std::string::npos) {
                movers.push_back(file.path());
            }
        }
        for (const auto& mover : movers) {
            files::remove(mover);
        }
    }

    std::string quoted(const std::string& name) const { return "\"" + (folder / name).string() + "\""; }

    // Safe to call on a thread of its own, one at a time.
    Ran run(const std::string& arguments) const {
        const auto errors = folder / "errors.txt";
        const auto program = root / "build" / "dev" / "orrery-run.exe";
        // cmd takes the outer pair of quotes off and leaves the ones inside.
        const auto line = "\"\"" + program.string() + "\" \"" + folder.string() + "\" " + arguments + " 2>\"" + errors.string() + "\"\"";
        auto pipe = _popen(line.c_str(), "rb");
        std::string said;
        char part[4096];
        for (size_t got = 0; (got = std::fread(part, 1, sizeof part, pipe)) > 0;) said.append(part, got);

        Ran ran;
        ran.exit = _pclose(pipe);

        // A line printed on the way starts with {" and the document at the end never does.
        std::istringstream printed(said);
        std::string rest;
        for (std::string next; std::getline(printed, next);) {
            if (next.starts_with("{\"")) {
                ran.lines.push_back(orrery::parse(next).value());
            } else {
                rest += next + "\n";
            }
        }
        if (auto out = orrery::parse(rest); out.ok()) ran.out = out.value();
        if (auto err = orrery::parse(slurp(errors)); err.ok()) ran.err = err.value();
        return ran;
    }

    void say(int port, const std::string& with) const {
        files::create_directories(folder / ".orrery");
        REQUIRE(orrery::Address{orrery::platform::pid(), port, with}.write(folder).ok());
    }
};

// A real hub over the workspace, inside this process. It knows the builtin components only, as orrery-hub does. Whoever
// reads hub.json is passed on to it through a door of the test's own, which sees when the runner has been given the scene.
struct Serving {
    orrery::Schema schema;
    orrery::Migrations migrations;
    std::unique_ptr<Hub> hub;
    std::unique_ptr<orrery::Server> server;
    httplib::Server door;
    int port = door.bind_to_any_port("127.0.0.1");
    std::atomic<int> reads = 0; // of the scene, by the runner
    std::thread listener;

    explicit Serving(const Workspace& workspace) {
        orrery::builtin(schema);
        hub = std::move(Hub::open(workspace.folder, schema, migrations).value());
        server = std::make_unique<orrery::Server>(*hub, token);
        const int behind = server->listen().value();

        door.Post("/rpc", [this, behind](const httplib::Request& request, httplib::Response& response) {
            httplib::Client client("127.0.0.1", behind);
            client.set_read_timeout(std::chrono::seconds(40));
            const httplib::Headers headers{{"Authorization", request.get_header_value("Authorization")}};
            auto answer = client.Post("/rpc", headers, request.body, "application/json");
            if (!answer) {
                response.status = httplib::StatusCode::InternalServerError_500;
                return;
            }

            response.status = answer->status;
            response.set_content(answer->body, "application/json");

            const Json asked = orrery::parse(request.body).value();
            if (asked["method"] == Json("scene.read") && asked["params"]["maker"] == Json("remy.run")) {
                reads++;
            }
        });
        listener = std::thread([this] { door.listen_after_bind(); });
        door.wait_until_ready();
        workspace.say(port, token);
    }
    ~Serving() {
        door.stop();
        listener.join();
        server.reset();
    }

    Json send(const std::string& method, const Json& params) const { return orrery::ask(port, token, {method, params, "kit"}).value(); }

    // Waits until the runner has been given the scene, and gives up after twenty seconds. That it has asked for something isn't
    // enough, as it asks for status first, and an edit made then would already be in the scene it reads.
    void await() const {
        const auto deadline = orrery::platform::now() + 20;
        while (reads == 0 && orrery::platform::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        REQUIRE(reads > 0);
    }

    void rename(const std::string& name) const { send("object.set", Json::Map{{"id", lamp}, {"path", "name"}, {"value", name}}); }
};

// Saves the stand, with these components on the bulb inside it.
void saveStand(const files::path& folder, const Json::Map& components) {
    orrery::Migrations migrations;
    orrery::Prefab prefab{stand, "Stand", base, {}, migrations.latest("prefab")};

    orrery::Record bottom;
    bottom.id = base;
    bottom.name = "Stand";
    bottom.version = migrations.latest("object");
    bottom.components["transform"] = Json::Map();
    prefab.objects[base] = bottom;

    orrery::Record inside;
    inside.id = bulb;
    inside.name = "Bulb";
    inside.parent = base;
    inside.version = migrations.latest("object");
    for (const auto& [name, values] : components) {
        inside.components[name] = values;
    }
    prefab.objects[bulb] = inside;

    REQUIRE(orrery::Project::open(folder).value().savePrefab(prefab).ok());
}


// Saves an instance of the stand, whose bulb gives this much light.
void saveInstance(const files::path& folder, Id id, double lumens) {
    orrery::Migrations migrations;
    orrery::Record record;
    record.id = id;
    record.name = "Copy";
    record.prefab = stand;
    record.version = migrations.latest("object");
    record.overrides = Json::Map{{bulb.text(), Json::Map{{"light", Json::Map{{"lumens", lumens}}}}}};

    REQUIRE(orrery::Project::open(folder).value().save(scene, record).ok());
}


// The test as the hub. It gives the scene as the files had it when it was made, and hands out these changes in one call to
// changes, after a few that bring nothing.
struct Scripted {
    httplib::Server http;
    int port = http.bind_to_any_port("127.0.0.1");
    std::atomic<int> calls = 0;
    std::thread listener;
    std::function<void()> handing = [] {}; // runs just before the changes are handed out, when the runner has loaded
    bool dies = false;                     // fails every status after the first
    std::atomic<int> looks = 0;            // at status
    bool outgrown = false;                 // refuses every read of the scene after the first, as too big
    std::atomic<int> reads = 0;
    std::atomic<int> ended = 0; // how many calls to changes had come when the run's ticks were over

    // then is handed out in the call after the one with changes, for what is too big for one answer.
    Scripted(const Workspace& workspace, Json::List changes, Json::List then = {}) {
        Json::Map objects;
        for (const auto& file : files::directory_iterator(workspace.folder / "scenes" / scene.text() / "objects")) {
            Json object = orrery::parse(slurp(file.path())).value();
            object.erase("id");
            objects.emplace(file.path().stem().string(), std::move(object));
        }
        const Json whole = Json::Map{{"id", scene.text()}, {"name", "Room"}, {"seq", 0}, {"hash", ""}, {"objects", objects}};

        http.Post("/rpc", [this, changes, then, whole](const httplib::Request& request, httplib::Response& response) {
            const Json asked = orrery::parse(request.body).value();
            Json result = Json::Map{{"seq", 0}};
            if (asked["method"] == Json("scene.read")) {
                result = whole;
                if (reads++ > 0 && outgrown) {
                    const Json refusal = Json::Map{{"code", "range"}, {"path", "scene"}, {"detail", "Too big."}};
                    const Json said = Json::Map{{"jsonrpc", "2.0"}, {"id", 1}, {"error", Json::Map{{"data", refusal}}}};
                    response.set_content(orrery::write(said), "application/json");
                    return;
                }
            }
            if (asked["method"] == Json("changes")) {
                // As a hub does when it has nothing, so that the runner's link doesn't call in a tight loop.
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                const int call = calls++;
                if (call == quietCalls) {
                    handing();
                }
                result["changes"] = call == quietCalls ? changes : call == quietCalls + 1 ? then : Json::List();
            }
            // A runner asks for status before it reads the scene, and again after its last tick. The link goes on calling after
            // that, while the run prints and writes its recording.
            if (asked["method"] == Json("status")) {
                ended = calls.load();
                if (dies && looks++ > 0) {
                    response.status = httplib::StatusCode::InternalServerError_500;
                    return;
                }
            }
            response.set_content(orrery::write(Json::Map{{"jsonrpc", "2.0"}, {"id", 1}, {"result", result}}), "application/json");
        });
        listener = std::thread([this] { http.listen_after_bind(); });
        http.wait_until_ready();
        workspace.say(port, token);
    }
    ~Scripted() {
        http.stop();
        listener.join();
    }

    // Gives back whether the runner heard the changes before its last tick. A change that comes after it is in no run, so such a
    // run gets another go.
    bool heard() const { return ended > quietCalls + laterCalls; }
};

// Something on the hub's port that can't give a scene, and counts how often it's asked for one.
struct Unready {
    httplib::Server http;
    int port = http.bind_to_any_port("127.0.0.1");
    std::atomic<int> reads = 0;
    std::thread listener;

    explicit Unready(const Workspace& workspace) {
        http.Post("/rpc", [this](const httplib::Request&, httplib::Response& response) {
            reads++;
            response.status = httplib::StatusCode::InternalServerError_500;
        });
        listener = std::thread([this] { http.listen_after_bind(); });
        http.wait_until_ready();
        workspace.say(port, token);
    }
    ~Unready() {
        http.stop();
        listener.join();
    }
};

// The seqs a run echoed, in the order it printed them.
std::vector<uint64_t> echoed(const Ran& ran) {
    std::vector<uint64_t> seqs;
    for (const auto& line : ran.lines) {
        if (line.has("edit")) {
            seqs.push_back(static_cast<uint64_t>(line["edit"].asInt()));
        }
    }
    return seqs;
}

// Whether these run upwards from the one after since, with none left out.
bool unbroken(const std::vector<uint64_t>& seqs, uint64_t since) {
    for (size_t each = 0; each < seqs.size(); each++) {
        if (seqs[each] != since + 1 + each) {
            return false;
        }
    }
    return true;
}

std::ptrdiff_t gone(const Ran& ran) { return std::ranges::count(ran.lines, Json(Json::Map{{"hub", "gone"}})); }

Json change(const std::string& id, const std::string& path, Json value, const std::string& in = scene.text()) {
    // What is expected is never what's there, as the runner has to leave it off.
    Json::Map params{{"id", id}, {"path", path}, {"value", std::move(value)}, {"expect", "something else"}};
    return Json::Map{{"seq", 0}, {"maker", "kit"}, {"method", "object.set"}, {"params", params}, {"scene", in}};
}

} // namespace

TEST_CASE_FIXTURE(Workspace, "the runner prints one hash for one run, and its recording plays back") {
    auto first = run("scene=Room ticks=600 seed=5 sample record=" + quoted("run.replay"));
    auto second = run("scene=Room ticks=600 seed=5 sample");
    auto other = run("scene=Room ticks=600 seed=6 sample");
    REQUIRE(first.exit == 0);
    CHECK(first.out["ticks"] == Json(600));
    CHECK(first.out["problems"] == Json(Json::List()));
    CHECK(first.out["hash"] == second.out["hash"]);
    CHECK(first.out["hash"] != other.out["hash"]);

    auto played = run("scene=Room sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["hash"] == first.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a replay whose recorded hash is wrong prints its run and fails") {
    REQUIRE(run("scene=Room ticks=60 sample record=" + quoted("run.replay")).exit == 0);
    auto replay = orrery::readReplay(slurp(folder / "run.replay")).value();
    replay.hash[0] = replay.hash[0] == '0' ? '1' : '0';
    spit(folder / "run.replay", orrery::writeReplay(replay).value());

    auto played = run("sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 1);
    CHECK(played.out["hash"].isText());
    CHECK(played.err["want"] == Json(replay.hash));
    CHECK(played.err["got"] == played.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a replay over a level that has changed since is refused") {
    REQUIRE(run("scene=Room ticks=60 sample record=" + quoted("run.replay")).exit == 0);
    orrery::Migrations migrations;
    orrery::Record added;
    added.id = right;
    added.name = "Late";
    added.version = migrations.latest("object");
    REQUIRE(orrery::Project::open(folder).value().save(scene, added).ok());
    spit(folder / "scenes" / scene.text() / "objects" / (wanderer + ".json"), "{");

    auto played = run("sample replay=" + quoted("run.replay"));

    CHECK(played.exit == 1);
    CHECK(played.out["ticks"] == Json(0));
    REQUIRE(played.out["problems"].asList().size() == 1);
    CHECK(played.out["problems"][0]["file"].asText().find(wanderer) != std::string::npos);
    CHECK(played.err["code"] == Json("stale"));
    CHECK(played.err["path"] == Json("start"));
}

TEST_CASE_FIXTURE(Workspace, "twenty processes of one run give one hash") {
    std::set<std::string> hashes;
    for (int each = 0; each < 20; each++) {
        auto ran = run("scene=Room ticks=120 seed=3 sample");
        REQUIRE(ran.exit == 0);
        hashes.insert(ran.out["hash"].asText());
    }
    CHECK(hashes.size() == 1);
}

TEST_CASE_FIXTURE(Workspace, "a run that can't be made is refused with its code") {
    const auto code = [this](const std::string& arguments) {
        auto ran = run(arguments);
        CHECK(ran.exit == 1);
        CHECK(ran.out.isNull());
        return ran.err["code"].asText();
    };
    CHECK(code("scene=Nowhere ticks=1") == "notFound");
    CHECK(code("scene=Room ticks=1 loudly") == "unknown");
    CHECK(code("scene=Room ticks=1 frozen") == "invalid");
    CHECK(code("scene=Room ticks=1 echo") == "invalid");
    CHECK(code("scene=Room ticks=-1") == "range");
    CHECK(code("scene=Room ticks=1 ticks=2") == "invalid");
    CHECK(code("scene=Room ticks=1 hub --maker \"\"") == "invalid");
    CHECK(code("replay=" + quoted("none.replay") + " ticks=1") == "invalid");
    CHECK(code("scene=Room ticks=1 hub --maker remy") == "notFound"); // no hub is running
}


TEST_CASE_FIXTURE(Workspace, "a refused tick rate is listed, and the run goes at the default") {
    const auto at = [this](const std::string& rate) {
        const auto text = "{\n  \"tickRate\": " + rate + ",\n  \"v\": 1\n}\n";
        spit(folder / "settings" / "simulation.json", text);

        auto ran = run("scene=Room ticks=120 seed=5 sample");
        REQUIRE(ran.exit == 0);
        return ran;
    };

    auto refused = at("0");
    auto usual = at("60");
    auto slower = at("30");

    REQUIRE(refused.out["problems"].asList().size() == 1);
    CHECK(refused.out["problems"][0]["file"] == Json("settings/simulation.json"));
    CHECK(refused.out["problems"][0]["code"] == Json("range"));
    CHECK(refused.out["problems"][0]["path"] == Json("tickRate"));
    CHECK(usual.out["problems"] == Json(Json::List()));

    // The movers' positions depend on the length of a tick, so the hash shows the rate.
    CHECK(refused.out["hash"] == usual.out["hash"]);
    CHECK(usual.out["hash"] != slower.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a level with instances runs, plays back and gives one hash every time") {
    saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}, {"velocity", Json::Map()}, {"wander", Json::Map()}});
    saveInstance(folder, left, 100.0);
    saveInstance(folder, right, 200.0);

    auto first = run("scene=Room ticks=120 seed=3 sample record=" + quoted("run.replay"));
    REQUIRE(first.exit == 0);
    CHECK(first.out["problems"] == Json(Json::List()));

    auto played = run("sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["problems"] == Json(Json::List()));
    CHECK(played.out["hash"] == first.out["hash"]);

    std::set<std::string> hashes{first.out["hash"].asText()};
    for (int each = 1; each < 20; each++) {
        auto ran = run("scene=Room ticks=120 seed=3 sample");
        REQUIRE(ran.exit == 0);
        hashes.insert(ran.out["hash"].asText());
    }
    CHECK(hashes.size() == 1);
}

TEST_CASE_FIXTURE(Workspace, "one different override in an instance gives a different hash") {
    saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}});

    const auto hashAt = [this](double lumens) {
        saveInstance(folder, left, lumens);
        auto ran = run("scene=Room ticks=60 seed=3 sample");
        REQUIRE(ran.exit == 0);
        CHECK(ran.out["problems"] == Json(Json::List()));
        return ran.out["hash"].asText();
    };

    const auto dim = hashAt(100.0);
    const auto bright = hashAt(200.0);

    CHECK(dim != bright);
    CHECK(hashAt(100.0) == dim);
}

TEST_CASE_FIXTURE(Workspace, "an instance whose prefab is missing is one problem that names it") {
    saveInstance(folder, left, 100.0);

    auto ran = run("scene=Room ticks=10 sample");

    CHECK(ran.exit == 0);
    CHECK(ran.out["ticks"] == Json(10));
    REQUIRE(ran.out["problems"].asList().size() == 1);
    CHECK(ran.out["problems"][0]["code"] == Json("notFound"));
    CHECK(ran.out["problems"][0]["path"] == Json("prefab"));
    CHECK(ran.out["problems"][0]["detail"].asText().find(stand.text()) != std::string::npos);
}

TEST_CASE_FIXTURE(Workspace, "a hub's edit inside an instance lands in a linked runner") {
    saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}});
    saveInstance(folder, left, 100.0);
    Serving serving(*this);

    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 sample hub pace=real --maker remy"); });
    serving.await();
    const auto inside = orrery::derive(left, bulb).text();
    serving.send("object.set", Json::Map{{"id", inside}, {"path", "light.lumens"}, {"value", 300.0}});

    auto ran = running.get();
    INFO("The run printed ", orrery::write(ran.out));
    CHECK(ran.exit == 0);
    CHECK(ran.out["edits"] == Json(1));
}

TEST_CASE_FIXTURE(Workspace, "a change made in the hub reaches a linked runner") {
    Serving serving(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 sample hub pace=real --maker remy"); });
    serving.await();
    serving.rename("Lantern");

    auto ran = running.get();
    CHECK(ran.exit == 0);
    CHECK(ran.out["edits"] == Json(1));
}

TEST_CASE_FIXTURE(Workspace, "a recording made while linked plays its edit back on the same tick") {
    Ran ran;
    bool heard = false;

    // A run that ends before its runner has heard the change says nothing about it, so a longer one is tried. What the run
    // made of the change plays no part in that, or a change that was heard and lost would get another go.
    for (int ticks = firstTicks; !heard && ticks <= tickLimit; ticks *= 2) {
        Scripted hub(*this, {change(wanderer, "wander.speed", 9.0, "s_000000000000"), change(wanderer, "wander.speed", 3.0)});
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub pace=real --maker remy record=" + quoted("run.replay"));
        REQUIRE(ran.exit == 0);
        heard = hub.heard();
    }

    REQUIRE(heard);
    CHECK(ran.out["edits"] == Json(1));

    auto replay = orrery::readReplay(slurp(folder / "run.replay")).value();
    REQUIRE(replay.frames.size() == 1);
    CHECK(replay.frames.begin()->first > 0);
    CHECK(run("sample replay=" + quoted("run.replay")).exit == 0);

    replay.frames.clear();
    spit(folder / "without.replay", orrery::writeReplay(replay).value());
    CHECK(run("sample replay=" + quoted("without.replay")).exit == 1);
}

TEST_CASE_FIXTURE(Workspace, "a recording runner that meets a prefab ends with code 3 and a whole replay") {
    // In one batch, so that the sets are in hand before the prefab is.
    const Json::List changes{change(lamp, "name", "One"), change(lamp, "name", "Two"), change(lamp, "name", "Three"),
                             Json::Map{{"seq", 0},
                                       {"maker", "kit"},
                                       {"method", "prefab.create"},
                                       {"params", Json::Map{{"from", lamp}, {"id", stand.text()}}},
                                       {"scene", scene.text()}}};
    Ran ran;
    ran.exit = 0;

    // A run that ends before its runner has heard the batch exits with 0, so a longer one is tried.
    for (int ticks = firstTicks; ran.exit == 0 && ticks <= tickLimit; ticks *= 2) {
        Scripted hub(*this, changes);
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub pace=real --maker remy record=" + quoted("run.replay"));
    }

    REQUIRE(ran.exit == 3);
    CHECK(ran.err["code"] == Json("conflict"));
    CHECK(ran.err["path"] == Json("record"));
    CHECK(ran.out["edits"] == Json(0));
    auto replay = orrery::readReplay(slurp(folder / "run.replay"));
    REQUIRE(replay.ok());
    CHECK(Json(replay.value().ticks) == ran.out["ticks"]);
    CHECK(replay.value().frames.empty());

    auto played = run("sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["hash"] == ran.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a prefab pulled during a linked run arrives with its instance") {
    Serving serving(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 hub pace=real --maker remy"); });
    serving.await();

    saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}});
    saveInstance(folder, left, 100.0);
    const auto instance = folder / "scenes" / scene.text() / "objects" / (left.text() + ".json");
    serving.hub->outside({folder / orrery::Project::prefabFile(stand), instance});

    auto ran = running.get();
    INFO("The run printed ", orrery::write(ran.out));
    REQUIRE(ran.exit == 0);
    CHECK(ran.out["world"] == Json(orrery::hex(serving.hub->hash(scene))));
    for (const auto& event : ran.out["events"].asList()) {
        CHECK(event["name"] != Json("edit.refused"));
    }
}

TEST_CASE_FIXTURE(Workspace, "a recording too long to play back is refused and not written") {
    // Two of these are more than a replay file holds, and more than one answer from a hub does.
    const std::string name(5 * 1024 * 1024, 'a');
    Ran ran;
    bool heard = false;

    for (int ticks = firstTicks; !heard && ticks <= tickLimit; ticks *= 2) {
        // An earlier go that ended before its changes were heard leaves a small recording behind.
        files::remove(folder / "run.replay");
        Scripted hub(*this, {change(lamp, "name", name)}, {change(lamp, "name", name)});
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub pace=real --maker remy record=" + quoted("run.replay"));
        heard = hub.heard();
    }

    REQUIRE(heard);
    CHECK(ran.exit == 1);
    CHECK(ran.out["edits"] == Json(2));
    CHECK(ran.err["code"] == Json("invalid"));
    CHECK(ran.err["path"] == Json("frames"));
    CHECK_FALSE(files::exists(folder / "run.replay"));
}

TEST_CASE_FIXTURE(Workspace, "a runner whose hub stops keeps ticking and starts again from the next hub's scene") {
    still();
    auto first = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 hub echo pace=real --maker remy"); });
    first->await();
    first.reset();

    // Its second read shows that the first failed, and that the line about it has been printed.
    auto unready = std::make_unique<Unready>(*this);
    const auto deadline = orrery::platform::now() + 20;
    while (unready->reads < 2 && orrery::platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(unready->reads >= 2);
    unready.reset();

    Serving second(*this);
    spit(folder / "scenes" / scene.text() / "scene.json", "{");
    // Not the lamp, as the hub won't save over a file somebody has typed into.
    spit(folder / "scenes" / scene.text() / "objects" / (door + ".json"), "{");
    second.await();
    second.rename("Lantern");

    auto ran = running.get();
    CHECK(ran.exit == 0);
    CHECK(ran.out["ticks"] == Json(600));
    CHECK(gone(ran) == 1);
    CHECK(echoed(ran) == std::vector<uint64_t>{1});
    CHECK(ran.out["world"] == Json(orrery::hex(second.hub->hash(scene))));
    CHECK(ran.out["problems"] == Json(Json::List()));
}

TEST_CASE_FIXTURE(Workspace, "a recording runner whose hub stops ends with code 3 and a whole replay") {
    auto serving = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async,
                              [this] { return run("scene=Room ticks=1200 hub pace=real --maker remy record=" + quoted("run.replay")); });
    serving->await();
    serving.reset();

    auto ran = running.get();
    REQUIRE(ran.exit == 3);
    CHECK(ran.err["path"] == Json("hub"));
    CHECK(gone(ran) == 0);
    CHECK(ran.out["ticks"].asInt() < 1200);
    auto replay = orrery::readReplay(slurp(folder / "run.replay"));
    REQUIRE(replay.ok());
    CHECK(Json(replay.value().ticks) == ran.out["ticks"]);

    auto played = run("replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["hash"] == ran.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a runner whose hub dies just before its last tick says so") {
    Scripted hub(*this, {});
    hub.dies = true;

    // Too short a run for its link to have noticed anything.
    auto ran = run("scene=Room ticks=2 sample hub --maker remy");

    CHECK(ran.exit == 0);
    REQUIRE(ran.out["problems"].asList().size() == 1);
    CHECK(ran.out["problems"][0]["file"] == Json(".orrery/hub.json"));
}

TEST_CASE_FIXTURE(Workspace, "a runner whose hub never comes back finishes and says so") {
    still();
    auto serving = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 sample hub pace=real --maker remy"); });
    serving->await();
    serving.reset();
    files::remove(folder / ".orrery" / "hub.json");

    auto ran = running.get();
    CHECK(ran.exit == 0);
    CHECK(ran.out["ticks"] == Json(600));
    CHECK(gone(ran) == 1);
    REQUIRE(ran.out["problems"].asList().size() == 1);
    CHECK(ran.out["problems"][0]["file"] == Json(".orrery/hub.json"));
}

TEST_CASE_FIXTURE(Workspace, "a runner linked while eight makers write ends with the hub's scene") {
    // An object for every set, so that a set the runner missed isn't put right by a later one.
    constexpr int sets = writers * setsEach;
    orrery::Migrations migrations;
    auto project = orrery::Project::open(folder).value();
    orrery::Random random(11);
    std::vector<std::string> objects;
    for (int each = 0; each < sets; each++) {
        orrery::Record post;
        post.id = Id::make(Id::Kind::object, random);
        post.name = "Post";
        post.version = migrations.latest("object");
        REQUIRE(project.save(scene, post).ok());
        objects.push_back(post.id.text());
    }

    Serving serving(*this);
    std::atomic<int> refused = 0;
    bool reached = false;

    // A run that ends before the last write says nothing about it, so a longer one is tried. A gap fails at once.
    for (int ticks = 600, go = 0; !reached && ticks <= 4800; ticks *= 2, go++) {
        std::vector<std::thread> threads;
        for (int writer = 0; writer < writers; writer++) {
            threads.emplace_back([&, writer, go] {
                for (int each = 0; each < setsEach; each++) {
                    const auto& object = objects[static_cast<size_t>(each * writers + writer)];
                    const Json params = Json::Map{{"id", object}, {"path", "name"}, {"value", std::to_string(go)}};
                    if (!serving.hub->run({"object.set", params, "maker" + std::to_string(writer)}).ok()) {
                        refused++;
                    }
                }
            });
        }

        // Started with the writers part of the way through.
        while (serving.hub->seq() < static_cast<uint64_t>(go * sets + setsEach)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        auto ran = run("scene=Room ticks=" + std::to_string(ticks) + " hub echo pace=real --maker remy");
        for (auto& thread : threads) {
            thread.join();
        }

        REQUIRE(ran.exit == 0);
        const auto since = static_cast<uint64_t>(ran.out["seq"].asInt());
        const auto seqs = echoed(ran);
        REQUIRE(unbroken(seqs, since));
        reached = !seqs.empty() && since + seqs.size() == serving.hub->seq();
        if (reached) {
            CHECK(ran.out["world"] == Json(orrery::hex(serving.hub->hash(scene))));
        }
    }

    CHECK(reached);
    CHECK(refused == 0);
}

TEST_CASE_FIXTURE(Workspace, "a frozen runner holds the level as it stood at its seq") {
    Serving serving(*this);
    std::atomic<bool> exited = false;
    std::vector<std::thread> threads;
    for (int writer = 0; writer < writers; writer++) {
        threads.emplace_back([&, writer] {
            // No fixed count, so that they're writing before the runner's seq and after it.
            for (int each = 0; !exited; each++) {
                const auto name = std::to_string(writer) + "-" + std::to_string(each);
                const Json params = Json::Map{{"id", lamp}, {"path", "name"}, {"value", name}};
                serving.hub->run({"object.set", params, "maker" + std::to_string(writer)});
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        });
    }

    // Nobody can ask for a read at a seq that has gone by, so the level is read first and brought up to the runner's.
    auto before = orrery::start(serving.port, token, "kit", "Room");
    auto ran = run("scene=Room ticks=120 hub frozen echo pace=real --maker remy");
    const auto end = serving.hub->seq();
    exited = true;
    for (auto& thread : threads) {
        thread.join();
    }

    REQUIRE(before.ok());
    REQUIRE(ran.exit == 0);
    const auto seq = static_cast<uint64_t>(ran.out["seq"].asInt());
    CHECK(end > seq);
    CHECK(ran.lines.empty());
    CHECK(ran.out["edits"] == Json(0));

    orrery::Prefabs prefabs;
    orrery::Commands commands(serving.schema, serving.migrations, prefabs);
    orrery::World world(serving.schema);
    orrery::Random ids(1);
    REQUIRE(orrery::fill(world, before.value().objects, serving.migrations).ok());
    const Json log = serving.send("changes", Json::Map{{"since", before.value().seq}});
    for (const auto& each : log["changes"].asList()) {
        if (static_cast<uint64_t>(each["seq"].asInt()) <= seq) {
            const orrery::Command command{each["method"].asText(), each["params"], each["maker"].asText()};
            REQUIRE(commands.apply(world, command, ids).ok());
        }
    }
    CHECK(ran.out["world"] == Json(orrery::hex(orrery::hash(world))));
}

TEST_CASE_FIXTURE(Workspace, "a linked runner reads no scene files") {
    still();
    Serving serving(*this);
    spit(folder / "scenes" / scene.text() / "scene.json", "{");
    spit(folder / "scenes" / scene.text() / "objects" / (door + ".json"), "{");

    auto ran = run("scene=Room ticks=2 hub --maker remy");

    REQUIRE(ran.exit == 0);
    CHECK(ran.out["problems"] == Json(Json::List()));
    CHECK(ran.out["seq"] == Json(0));
    CHECK(ran.out["world"] == Json(orrery::hex(serving.hub->hash(scene))));
}

TEST_CASE_FIXTURE(Workspace, "a prefab placed while a runner is linked shows in its world") {
    saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}});
    Serving serving(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 hub pace=real --maker remy"); });
    serving.await();

    serving.send("object.create", Json::Map{{"scene", "Room"}, {"name", "Copy"}, {"prefab", stand.text()}});

    auto ran = running.get();
    REQUIRE(ran.exit == 0);
    CHECK(ran.out["seq"] == Json(1));
    CHECK(ran.out["world"] == Json(orrery::hex(serving.hub->hash(scene))));
    CHECK(gone(ran) == 0);
}

TEST_CASE_FIXTURE(Workspace, "a scene too big to read again ends a linked run") {
    const Json::List changes{Json::Map{{"seq", 1},
                                       {"maker", "kit"},
                                       {"method", "prefab.create"},
                                       {"params", Json::Map{{"from", lamp}, {"id", stand.text()}}},
                                       {"scene", scene.text()}}};
    Ran ran;
    ran.exit = 0;

    for (int ticks = firstTicks; ran.exit == 0 && ticks <= tickLimit; ticks *= 2) {
        Scripted hub(*this, changes);
        hub.outgrown = true;
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub pace=real --maker remy");
    }

    CHECK(ran.exit == 1);
    CHECK(ran.err["code"] == Json("range"));
    CHECK(ran.err["path"] == Json("scene"));
}

TEST_CASE_FIXTURE(Workspace, "every edit is echoed once with the tick that applied it") {
    constexpr int sets = 50;
    std::vector<uint64_t> seqs;
    Ran ran;

    // A link can start late, and a run that ends first echoes too few, so a longer one is tried.
    for (int ticks = firstTicks; seqs.size() < sets && ticks <= tickLimit; ticks *= 2) {
        Serving serving(*this);
        auto running = std::async(std::launch::async, [this, ticks] {
            return run("scene=Room ticks=" + std::to_string(ticks) + " hub echo pace=real --maker remy");
        });
        serving.await();
        for (int each = 0; each < sets; each++) {
            serving.rename(std::to_string(ticks) + "-" + std::to_string(each));
        }

        ran = running.get();
        REQUIRE(ran.exit == 0);
        seqs = echoed(ran);
        REQUIRE(unbroken(seqs, 0));
    }

    CHECK(seqs.size() == sets);
    int64_t last = 0;
    for (const auto& line : ran.lines) {
        CHECK(line["tick"].asInt() >= last);
        last = line["tick"].asInt();
        CHECK(last >= 1);
        CHECK(last <= ran.out["ticks"].asInt());
    }
}

TEST_CASE_FIXTURE(Workspace, "an edit the run refuses is echoed with the tick of its refusal") {
    Ran ran;

    for (int ticks = firstTicks; ran.lines.empty() && ticks <= tickLimit; ticks *= 2) {
        Scripted hub(*this, {change("e_000000000009", "name", "Nobody")});
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub echo pace=real --maker remy record=" + quoted("run.replay"));
        REQUIRE(ran.exit == 0);
    }

    REQUIRE(ran.lines.size() == 1);
    std::vector<Json> refusals;
    for (const auto& event : ran.out["events"].asList()) {
        if (event["name"] == Json("edit.refused")) {
            refusals.push_back(event);
        }
    }
    REQUIRE(refusals.size() == 1);
    CHECK(ran.lines[0]["tick"] == refusals[0]["tick"]);
    // The recording counts before the step, so its frame is one less.
    const auto replay = orrery::readReplay(slurp(folder / "run.replay")).value();
    REQUIRE(replay.frames.size() == 1);
    CHECK(static_cast<int64_t>(replay.frames.begin()->first) == ran.lines[0]["tick"].asInt() - 1);
}


TEST_CASE_FIXTURE(Workspace, "a linked run names an object the hub couldn't load, as a run from the files does") {
    // The door's parent, so that the door can't load either and there are two to name.
    still();
    spit(folder / "scenes" / scene.text() / "objects" / "e_jjm925ftyp4e.json", "{");
    Serving serving(*this);

    auto linked = run("scene=Room ticks=2 sample hub --maker remy");
    auto alone = run("scene=Room ticks=2 sample");

    CHECK(linked.exit == 0);
    CHECK(alone.exit == 0);
    REQUIRE(alone.out["problems"].asList().size() >= 2);
    CHECK(linked.out["problems"] == alone.out["problems"]);
}


TEST_CASE_FIXTURE(Workspace, "a linked run lists no problem from another scene, a prefab or other settings") {
    still();
    const auto cellar = folder / "scenes" / "s_000000000001";
    files::create_directories(cellar / "objects");
    spit(cellar / "scene.json", "{\n  \"id\": \"s_000000000001\",\n  \"name\": \"Cellar\",\n  \"v\": 1\n}\n");
    spit(cellar / "objects" / "e_000000000009.json", "{");
    const auto prefab = folder / orrery::Project::prefabFile(stand);
    files::create_directories(prefab.parent_path());
    spit(prefab, "{");
    spit(folder / "settings" / "input.json", "{");
    Serving serving(*this);
    REQUIRE(serving.send("status", Json::Map())["problems"].asList().size() == 3);

    auto ran = run("scene=Room ticks=2 sample hub --maker remy");

    CHECK(ran.exit == 0);
    CHECK(ran.out["problems"] == Json(Json::List()));
}


TEST_CASE_FIXTURE(Workspace, "a hub that comes back with a broken object has it in the run's problems") {
    still();
    auto first = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 sample hub pace=real --maker remy"); });
    first->await();
    first.reset();

    spit(folder / "scenes" / scene.text() / "objects" / (door + ".json"), "{");
    Serving second(*this);
    second.await();

    auto ran = running.get();
    CHECK(ran.exit == 0);
    REQUIRE(ran.out["problems"].asList().size() == 1);
    CHECK(ran.out["problems"][0]["file"] == Json("scenes/" + scene.text() + "/objects/" + door + ".json"));
}
