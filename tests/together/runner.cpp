// Runs orrery-run as somebody would, on copies of samples/minimal with some things that move. The build puts it in build/dev.

#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/server.h"
#include "hub/workspace.h"
#include "link/ask.h"
#include "project/project.h"
#include "sim/replay.h"

#include <doctest/doctest.h>
#include <httplib.h>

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
#include <string>
#include <system_error>
#include <thread>

using orrery::Hub;
using orrery::Id;
using orrery::Json;
namespace files = std::filesystem;

namespace {

const std::string token = "these-words-stand-in-for-a-token";
const std::string lamp = "e_kk91haf11gg0";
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

std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void spit(const files::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }

struct Ran {
    int exit = -1;
    Json out, err; // what it printed, null when it printed nothing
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
        if (auto out = orrery::parse(said); out.ok()) ran.out = out.value();
        if (auto err = orrery::parse(slurp(errors)); err.ok()) ran.err = err.value();
        return ran;
    }

    void say(int port, const std::string& with) const {
        files::create_directories(folder / ".orrery");
        REQUIRE(orrery::Address{orrery::platform::pid(), port, with}.write(folder).ok());
    }
};

// A real hub over the workspace, inside this process. It knows the builtin components only, as orrery-hub does.
struct Serving {
    orrery::Schema schema;
    orrery::Migrations migrations;
    std::unique_ptr<Hub> hub;
    std::unique_ptr<orrery::Server> server;
    int port = 0;

    explicit Serving(const Workspace& workspace) {
        orrery::builtin(schema);
        hub = std::move(Hub::open(workspace.folder, schema, migrations).value());
        server = std::make_unique<orrery::Server>(*hub, token);
        port = server->listen().value();
        workspace.say(port, token);
    }
    ~Serving() { server.reset(); }

    Json send(const std::string& method, const Json& params) const { return orrery::ask(port, token, {method, params, "kit"}).value(); }

    // Waits until the runner has asked this hub for something, and gives up after twenty seconds.
    void await() const {
        const auto deadline = orrery::platform::now() + 20;
        bool there = false;
        while (!there && orrery::platform::now() < deadline) {
            const Json status = send("status", Json::Map());
            for (const auto& maker : status["makers"].asList()) there = there || maker == Json("remy.run");
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        REQUIRE(there);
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


// The test as the hub. It hands out these changes in one call to changes, after a few that bring nothing. A runner has read
// its files before it first calls changes, so none of them can be in what it loaded.
struct Scripted {
    httplib::Server http;
    int port = http.bind_to_any_port("127.0.0.1");
    std::atomic<int> calls = 0;
    std::thread listener;
    std::function<void()> handing = [] {}; // runs just before the changes are handed out, when the runner has loaded
    bool dies = false;                     // answers one status and fails every one after it
    std::atomic<int> statuses = 0;
    std::atomic<int> ended = 0; // how many calls to changes had come when the run's ticks were over

    // then is handed out in the call after the one with changes, for what is too big for one answer.
    Scripted(const Workspace& workspace, Json::List changes, Json::List then = {}) {
        http.Post("/rpc", [this, changes, then](const httplib::Request& request, httplib::Response& response) {
            const Json asked = orrery::parse(request.body).value();
            Json result = Json::Map{{"seq", 0}};
            if (asked["method"] == Json("changes")) {
                // As a hub does when it has nothing, so that the runner's link doesn't call in a tight loop.
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                const int call = calls++;
                if (call == quietCalls) {
                    handing();
                }
                result["changes"] = call == quietCalls ? changes : call == quietCalls + 1 ? then : Json::List();
            }
            // A runner asks for status a second time after its last tick. The link goes on calling after that, while the run
            // prints and writes its recording.
            if (asked["method"] == Json("status") && statuses++ > 0) {
                ended = calls.load();
                if (dies) {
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

    auto played = run("sample replay=" + quoted("run.replay"));

    CHECK(played.exit == 1);
    CHECK(played.out.isNull());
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

TEST_CASE_FIXTURE(Workspace, "a prefab a hub makes during a linked run can be placed and played back") {
    const std::string made = "p_000000000002";
    const Json::List changes{Json::Map{{"seq", 0},
                                       {"maker", "kit"},
                                       {"method", "prefab.create"},
                                       {"params", Json::Map{{"from", lamp}, {"id", made}}},
                                       {"scene", scene.text()}},
                             Json::Map{{"seq", 0},
                                       {"maker", "kit"},
                                       {"method", "object.create"},
                                       {"params", Json::Map{{"id", right.text()}, {"name", "Second"}, {"prefab", made}}},
                                       {"scene", scene.text()}}};
    Ran ran;
    bool heard = false;

    for (int ticks = firstTicks; !heard && ticks <= tickLimit; ticks *= 2) {
        Scripted hub(*this, changes);
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub pace=real --maker remy record=" + quoted("run.replay"));
        REQUIRE(ran.exit == 0);
        heard = hub.heard();
    }

    REQUIRE(heard);
    CHECK(ran.out["edits"] == Json(2));

    auto played = run("sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["hash"] == ran.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a prefab pulled during a linked run arrives with its instance") {
    Serving serving(*this);
    auto running = std::async(std::launch::async, [this] {
        return run("scene=Room ticks=600 sample hub pace=real --maker remy record=" + quoted("run.replay"));
    });
    serving.await();

    saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}});
    saveInstance(folder, left, 100.0);
    const auto instance = folder / "scenes" / scene.text() / "objects" / (left.text() + ".json");
    serving.hub->outside({folder / orrery::Project::prefabFile(stand), instance});

    auto ran = running.get();
    INFO("The run printed ", orrery::write(ran.out));
    REQUIRE(ran.exit == 0);
    CHECK(ran.out["problems"] == Json(Json::List()));
    for (const auto& event : ran.out["events"].asList()) {
        CHECK(event["name"] != Json("edit.refused"));
    }
    // The instance, and then its override.
    CHECK(ran.out["edits"] == Json(2));

    // The pull left the instance in the scene, and the recording began without it.
    files::remove(instance);
    auto played = run("sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["hash"] == ran.out["hash"]);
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

TEST_CASE_FIXTURE(Workspace, "a prefab made in another scene during a run can be placed and played back") {
    const auto file = folder / orrery::Project::prefabFile(stand);
    const Json::List changes{Json::Map{{"seq", 0},
                                       {"maker", "kit"},
                                       {"method", "prefab.create"},
                                       {"params", Json::Map{{"from", base.text()}, {"id", stand.text()}}},
                                       {"scene", "s_000000000000"}},
                             Json::Map{{"seq", 0},
                                       {"maker", "kit"},
                                       {"method", "object.create"},
                                       {"params", Json::Map{{"id", right.text()}, {"name", "Second"}, {"prefab", stand.text()}}},
                                       {"scene", scene.text()}}};
    Ran ran;
    bool heard = false;

    for (int ticks = firstTicks; !heard && ticks <= tickLimit; ticks *= 2) {
        // A run has to load without the prefab, and an earlier go leaves its file behind.
        files::remove(file);
        Scripted hub(*this, changes);
        // As a hub does, the file is written before anybody hears of the prefab.
        hub.handing = [this] { saveStand(folder, {{"transform", Json::Map()}, {"light", Json::Map()}}); };
        ran = run("scene=Room ticks=" + std::to_string(ticks) + " sample hub pace=real --maker remy record=" + quoted("run.replay"));
        REQUIRE(ran.exit == 0);
        heard = hub.heard();
    }

    REQUIRE(heard);
    CHECK(ran.out["edits"] == Json(1));
    for (const auto& event : ran.out["events"].asList()) {
        CHECK(event["name"] != Json("edit.refused"));
    }

    auto played = run("sample replay=" + quoted("run.replay"));
    CHECK(played.exit == 0);
    CHECK(played.out["hash"] == ran.out["hash"]);
}

TEST_CASE_FIXTURE(Workspace, "a linked runner starts over with a new hub and takes its edits") {
    auto first = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 sample hub pace=real --maker remy"); });
    first->await();
    first.reset();

    Serving second(*this);
    second.await();
    second.rename("Lantern");

    auto ran = running.get();
    CHECK(ran.exit == 0);
    CHECK(ran.out["ticks"] == Json(600));
    CHECK(ran.out["edits"] == Json(1));
    CHECK(ran.out["problems"] == Json(Json::List()));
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
    auto serving = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async, [this] { return run("scene=Room ticks=600 sample hub pace=real --maker remy"); });
    serving->await();
    serving.reset();
    files::remove(folder / ".orrery" / "hub.json");

    auto ran = running.get();
    CHECK(ran.exit == 0);
    CHECK(ran.out["ticks"] == Json(600));
    REQUIRE(ran.out["problems"].asList().size() == 1);
    CHECK(ran.out["problems"][0]["file"] == Json(".orrery/hub.json"));
}
