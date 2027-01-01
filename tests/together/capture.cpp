// Takes pictures with orrery-run and with orrery capture, as somebody would, on copies of
// samples/room, and saves shaders under a runner that has reload on.

#include "running.h"

#include "../gpu/gpu.h"
#include "command/command.h"
#include "core/hash.h"
#include "core/picture.h"
#include "link/link.h"
#include "world/view.h"

#include <algorithm>
#include <cstdlib>
#include <future>
#include <share.h>

using orrery::Json;
using orrery::Picture;
namespace files = std::filesystem;

namespace {

const std::string scene = "s_rk7dkn2nftp2";
const std::string camera = "e_9ct8fk8t3mhf", table = "e_5m0yt9q6sax0", crate = "e_bqt537d5scg0";

// The arguments of a small picture from the room's camera.
const std::string small = " camera=Camera size=160x90 ";
// Everything orrery capture has to be told.
const std::string shooting = "scene=Room camera=Camera size=160x90 out=shot.png";
// The eight who move boxes while a capture is taken.
constexpr int writers = 8;
// In steps of a colour channel, how far two pictures of one level may be apart on one card.
constexpr int alike = 2;
// In s, how long a runner gets to open its card.
constexpr double openLimit = 60;
// In s, how long it gets to draw a saved shader.
constexpr double drawLimit = 20;
// The ticks of a reload run that a test sees to its end, 40 s of them, which outlasts the saves.
constexpr int reloadTicks = 2400;
// In s, how long it prints nothing before it's taken to have said all it will. That's eight looks.
constexpr double silence = 2;

// The cache every runner here shares, so that each shader is compiled once and no test touches the
// real one.
const Temporary cached{L"orrery capture cache"};


// Whether a card that isn't Windows' own software one traces rays here.
bool real() {
    return std::ranges::any_of(orrery::render::gpus(), [](const auto& card) { return card.traces && !card.software; });
}


// A copy of the sample room to run.
struct Room : Folder {
    Room() : Folder("orrery capture") {
        files::copy(root / "samples" / "room", folder, files::copy_options::recursive);
        _wputenv_s(L"ORRERY_CACHE", cached.path.c_str());
    }

    std::string capture(const std::string& name) const { return "capture=" + quoted(name); }

    // orrery capture, typed by somebody standing in from.
    Ran typed(const std::string& arguments, const files::path& from,
              const files::path& program = root / "build" / "dev" / "orrery.exe") const {
        return shell("cd /d \"" + from.string() + "\" && \"" + program.string() + "\" capture " + arguments + " --maker remy");
    }

    // Gives the runners a cache of their own. A card that's opened keeps its shaders there, so the
    // folder shows whether one was.
    files::path unopened() const {
        auto own = folder / "cache";
        _wputenv_s(L"ORRERY_CACHE", own.c_str());
        return own;
    }

    files::path object(const std::string& id) const { return folder / "scenes" / scene / "objects" / (id + ".json"); }

    void give(const std::string& id, const std::string& component, const Json& values) const {
        Json found = orrery::parse(slurp(object(id))).value();
        found[component] = values;
        std::ofstream(object(id), std::ios::binary) << orrery::write(found);
    }

    Picture picture(const std::string& name) const {
        auto bytes = slurp(folder / name);
        auto decoded = orrery::platform::decode({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()});
        REQUIRE(decoded.ok());
        return decoded.value();
    }

    // How many half-written files have been left beside a capture.
    int halves() const {
        int found = 0;
        for (const auto& file : files::directory_iterator(folder)) {
            found += file.path().extension() == ".tmp";
        }
        return found;
    }
};


// A room with shaders of its own, so that a test can save over one under a running runner.
struct Reloading : Room {
    const std::string surface = slurp(root / "shaders" / "surface.slang");

    Reloading() { files::copy(root / "shaders", folder / "shaders", files::copy_options::recursive); }

    const Named named{folder / "shaders"};

    orrery::platform::Program start(int ticks) const {
        auto started = orrery::platform::Program::start(root / "build" / "dev" / "orrery-run.exe",
                                                        {orrery::platform::spell(folder), "scene=Room", "ticks=" + std::to_string(ticks),
                                                         "pace=real", "reload", "camera=Camera", "size=160x90"});
        REQUIRE(started.ok());
        return std::move(started.value());
    }

    void save(const std::string& text) const { std::ofstream(folder / "shaders" / "surface.slang", std::ios::binary) << text; }

    // Waits for the runner to say it can draw a saved shader.
    void ready(orrery::platform::Program& runner) const {
        const auto line = runner.line(openLimit);
        REQUIRE(line);
        REQUIRE(*line == R"({"reload": "ready"})");
    }
};


// The next line a runner prints, or null when none comes in time.
Json next(orrery::platform::Program& runner) {
    const auto line = runner.line(drawLimit);
    if (!line) {
        return {};
    }

    INFO(*line);
    auto read = orrery::parse(*line);
    REQUIRE(read.ok());
    return read.value();
}


// The surface shader, with its pixel part writing a fourth picture where three are bound for it.
// Direct3D warns about that and still draws. It says nothing of a bound picture that's left unwritten.
std::string upsetting(std::string text) {
    const auto put = [&](const std::string& after, const std::string& line) {
        const auto at = text.find(after);
        REQUIRE(at != std::string::npos);
        text.insert(at + after.size(), "\n" + line);
    };
    put("uint object : SV_Target2;", "float4 extra : SV_Target3;");
    put("buffers.object = shaded.object;", "buffers.extra = 0;");

    return text;
}

// What the debug layer's warning of it has in it.
const std::string upset = "Render Target View bound to slot 3";


int apart(const Picture& one, const Picture& other) {
    auto difference = orrery::differ(one, other);
    REQUIRE(difference.ok());
    return difference.value().worst;
}

} // namespace

TEST_CASE_FIXTURE(Room, "a capture is a PNG of the size asked for" * doctest::skip(!gpu())) {
    // From inside the folder, to see that a short name comes back whole.
    const auto before = files::current_path();
    files::current_path(folder);
    auto ran = run("scene=Room ticks=3 camera=Camera size=320x180 capture=shot.png");
    files::current_path(before);

    INFO(orrery::write(ran.err));
    REQUIRE(ran.exit == 0);
    auto shot = picture("shot.png");
    CHECK(shot.width == 320);
    CHECK(shot.height == 180);
    CHECK(apart(shot, Picture{320, 180, std::vector<uint8_t>(320 * 180 * 4)}) > 0);
    CHECK(ran.out["gpu"].asText() != "");
    CHECK(ran.out["faults"] == Json(Json::List()));
    REQUIRE(ran.out["captures"].asList().size() == 1);
    CHECK(ran.out["captures"][0]["file"] == Json(orrery::platform::spell(folder / "shot.png")));
    CHECK(ran.out["captures"][0]["tick"] == Json(3));
    CHECK(ran.out["captures"][0]["ms"].asInt() > 0);
    // drawn stops before the PNG, and ms is the whole time rounded.
    const double drawn = ran.out["captures"][0]["drawn"].asNumber();
    CHECK(drawn > 0);
    CHECK(drawn <= ran.out["captures"][0]["ms"].asNumber() + 0.5);
}

TEST_CASE_FIXTURE(Room, "a run with no capture opens no GPU") {
    auto cache = unopened();

    auto ran = run("scene=Room ticks=3");

    REQUIRE(ran.exit == 0);
    CHECK_FALSE(ran.out.has("gpu"));
    CHECK_FALSE(ran.out.has("captures"));
    CHECK_FALSE(ran.out.has("faults"));
    CHECK_FALSE(files::exists(cache));
}

TEST_CASE_FIXTURE(Room, "a capture that can't be made is refused before a GPU is opened") {
    auto cache = unopened();
    const auto refused = [&](const std::string& arguments, const std::string& code, const std::string& path) {
        auto ran = run("scene=Room ticks=3 " + arguments);
        INFO(arguments, " said ", orrery::write(ran.err));
        CHECK(ran.exit == 1);
        CHECK(ran.out.isNull());
        CHECK(ran.err["code"] == Json(code));
        CHECK(ran.err["path"] == Json(path));
    };
    const std::string shot = capture("shot.png");

    refused(shot + " camera=Camera size=0x0", "range", "size");
    refused(shot + " camera=Camera size=15x90", "range", "size");
    refused(shot + " camera=Camera size=160x8193", "range", "size");
    refused(shot + " camera=Camera size=160", "invalid", "size");
    refused(shot + " camera=Camera size=160x", "invalid", "size");
    refused(shot + " camera=Camera size=axb", "invalid", "size");
    refused(capture("shot.jpg") + small, "invalid", "capture");
    refused(capture("gone/shot.png") + small, "notFound", "capture");
    refused(shot + " size=160x90", "invalid", "camera");
    refused(shot + " camera=Camera", "invalid", "size");
    refused("camera=Camera", "invalid", "camera");
    refused("size=160x90", "invalid", "size");
    refused("at=1", "invalid", "at");
    refused(shot + small + "at=4", "range", "at");
    refused(shot + small + "at=-1", "range", "at");
    refused(shot + small + "at=1,,2", "invalid", "at");
    refused(shot + small + "at=1,", "invalid", "at");
    refused("reload size=160x90", "invalid", "camera");
    refused("reload camera=Camera", "invalid", "size");
    refused("reload camera=Camera size=15x90", "range", "size");
    refused("reload at=1" + small, "invalid", "at");
    refused(shot + small + "reload", "invalid", "reload");
    refused("reload camera=Nobody size=160x90", "notFound", "camera");

    CHECK_FALSE(files::exists(cache));
}

TEST_CASE_FIXTURE(Room, "a replay takes no capture") {
    for (const std::string argument : {"capture=a.png", "camera=Camera", "size=16x16", "at=1", "reload"}) {
        auto ran = run("replay=none.replay " + argument);

        CHECK(ran.exit == 1);
        CHECK(ran.err["code"] == Json("invalid"));
        CHECK(ran.err["path"] == Json(argument.substr(0, argument.find('='))));
    }
}

TEST_CASE_FIXTURE(Room, "a capture from a camera that isn't there is refused") {
    auto cache = unopened();
    const auto refused = [&](const std::string& asked, const std::string& code) {
        auto ran = run("scene=Room ticks=3 size=160x90 camera=\"" + asked + "\" " + capture("shot.png"));
        INFO(asked, " said ", orrery::write(ran.err));
        CHECK(ran.exit == 1);
        CHECK(ran.out.isNull());
        CHECK(ran.err["code"] == Json(code));
        CHECK(ran.err["path"] == Json("camera"));
    };

    refused("Nobody", "notFound");
    refused("e_000000000009", "notFound");
    refused("Table", "mismatch");
    refused(table, "mismatch");
    give(table, "camera", Json::Map());
    give(table, "name", "Camera");
    refused("Camera", "invalid");

    CHECK_FALSE(files::exists(cache));
}

TEST_CASE_FIXTURE(Room, "a camera is found by its ID as well" * doctest::skip(!gpu())) {
    auto ran = run("scene=Room ticks=0 size=160x90 camera=" + camera + " " + capture("shot.png"));

    INFO(orrery::write(ran.err));
    CHECK(ran.exit == 0);
}

TEST_CASE_FIXTURE(Room, "one capture keeps its name and several gain their ticks" * doctest::skip(!gpu())) {
    auto once = run("scene=Room ticks=5 at=3,3" + small + capture("one.png"));
    REQUIRE(once.exit == 0);
    CHECK(once.out["captures"].asList().size() == 1);
    CHECK(files::exists(folder / "one.png"));

    auto twice = run("scene=Room ticks=5 at=5,0" + small + capture("two.png"));
    REQUIRE(twice.exit == 0);
    REQUIRE(twice.out["captures"].asList().size() == 2);
    CHECK(twice.out["captures"][0]["tick"] == Json(0));
    CHECK(twice.out["captures"][1]["tick"] == Json(5));
    CHECK(files::exists(folder / "two-0.png"));
    CHECK(files::exists(folder / "two-5.png"));
    CHECK_FALSE(files::exists(folder / "two.png"));
}

TEST_CASE_FIXTURE(Room, "ten captures in one run are each whole" * doctest::skip(!gpu())) {
    auto ran = run("scene=Room ticks=10 at=1,2,3,4,5,6,7,8,9,10" + small + capture("shot.png"));

    REQUIRE(ran.exit == 0);
    CHECK(ran.out["captures"].asList().size() == 10);
    for (int tick = 1; tick <= 10; tick++) {
        CHECK(picture("shot-" + std::to_string(tick) + ".png").width == 160);
    }
    CHECK(halves() == 0);
}

TEST_CASE_FIXTURE(Room, "a run with captures ends as the same run without them does" * doctest::skip(!gpu())) {
    // A box that slides and one that wanders, which draws on the run's random numbers.
    give(crate, "velocity", Json::Map{{"linear", Json::List{-1.0, 0.0, 0.0}}});
    give(table, "wander", Json::Map());
    const std::string asked = "scene=Room ticks=100 seed=5 sample ";

    auto plain = run(asked);
    auto pictured = run(asked + "at=0,10,20,30,40,50,60,70,80,90" + small + capture("shot.png"));

    REQUIRE(plain.exit == 0);
    REQUIRE(pictured.exit == 0);
    CHECK(pictured.out["captures"].asList().size() == 10);
    CHECK(pictured.out["hash"] == plain.out["hash"]);
    CHECK(pictured.out["world"] == plain.out["world"]);
    // The crate has slid, which shows in the flat colours of a room with no sun. Job 49 changes them.
    CHECK(apart(picture("shot-0.png"), picture("shot-90.png")) > alike);
}

TEST_CASE_FIXTURE(Room, "a capture taken while eight makers write is of the level at the seq it names" * doctest::skip(!gpu())) {
    Serving serving(*this);
    std::atomic<bool> exited = false;
    std::vector<std::thread> threads;
    for (int writer = 0; writer < writers; writer++) {
        threads.emplace_back([&, writer] {
            // Boxes the camera can see, so that a picture of another seq looks different. The room
            // has no sun, so it's drawn in flat colours until job 49, and the white crate is what
            // shows, against walls and a table of one grey.
            const std::string moved = writer % 2 ? table : crate;
            const double height = writer % 2 ? 0.75 : 0.25;
            for (int each = 0; !exited; each++) {
                const double across = -1.2 + 0.1 * ((each * 7 + writer * 3) % 25);
                const Json params = Json::Map{{"id", moved}, {"path", "transform.position"}, {"value", Json::List{across, height, -0.5}}};
                serving.hub->run({"object.set", params, "maker" + std::to_string(writer)});
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        });
    }

    // Nobody can ask for a read at a seq that has gone by, so the level is read first and brought up
    // to the runner's.
    auto before = orrery::start(serving.port, token, "kit", "Room");
    auto ran = run("scene=Room ticks=0 hub frozen camera=Camera size=320x180 " + capture("shot.png") + " --maker remy");
    const auto end = serving.hub->seq();
    exited = true;
    for (auto& thread : threads) {
        thread.join();
    }

    REQUIRE(before.ok());
    INFO(orrery::write(ran.err));
    REQUIRE(ran.exit == 0);
    const auto seq = static_cast<uint64_t>(ran.out["seq"].asInt());
    CHECK(end > seq);

    Quiet quiet;
    Level level(folder);
    orrery::Prefabs prefabs;
    orrery::Commands commands(level.schema, level.migrations, prefabs);
    orrery::Random ids(1);
    REQUIRE(orrery::fill(level.world, before.value().objects, level.migrations).ok());
    for (uint64_t since = before.value().seq; since < seq;) {
        const Json log = serving.send("changes", Json::Map{{"since", since}});
        REQUIRE_FALSE(log["changes"].asList().empty());
        for (const auto& each : log["changes"].asList()) {
            since = static_cast<uint64_t>(each["seq"].asInt());
            if (since <= seq) {
                const orrery::Command command{each["method"].asText(), each["params"], each["maker"].asText()};
                REQUIRE(commands.apply(level.world, command, ids).ok());
            }
        }
    }
    CHECK(ran.out["world"] == Json(orrery::hex(orrery::hash(level.world))));

    for (auto id : level.world.holding<orrery::Mesh>()) {
        REQUIRE(level.models.wait(level.world.read<orrery::Mesh>(id)->model).ok());
    }
    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);
    auto view = orrery::view(level.world, orrery::Id::parse(camera).value());
    REQUIRE(view.ok());
    auto expected = renderer.value()->capture(view.value(), 320, 180);
    REQUIRE(expected.ok());
    CHECK(apart(picture("shot.png"), expected.value()) <= alike);
}

TEST_CASE_FIXTURE(Room, "two runners capturing at once both get a whole picture" * doctest::skip(!gpu())) {
    const auto both = [this](const std::string& one, const std::string& other) {
        auto first = std::async(std::launch::async, [&] { return run("scene=Room ticks=0" + small + capture(one)); });
        auto second = run("scene=Room ticks=0" + small + capture(other));

        CHECK(first.get().exit == 0);
        CHECK(second.exit == 0);
    };

    both("one.png", "other.png");
    CHECK(apart(picture("one.png"), picture("other.png")) <= alike);

    both("shared.png", "shared.png");
    CHECK(apart(picture("one.png"), picture("shared.png")) <= alike);
    CHECK(halves() == 0);
}

TEST_CASE_FIXTURE(Room, "a capture of a level with a broken model says which" * doctest::skip(!gpu())) {
    std::ofstream(folder / "models" / "crate.gltf", std::ios::binary) << "{";

    auto ran = run("scene=Room ticks=0" + small + capture("shot.png"));

    REQUIRE(ran.exit == 0);
    REQUIRE(ran.out["faults"].asList().size() == 1);
    CHECK(ran.out["faults"][0]["path"] == Json("models/crate.gltf"));
    CHECK(ran.out["faults"][0]["code"].asText() != "");
    CHECK(ran.out["faults"][0]["detail"].asText() != "");
    CHECK(picture("shot.png").width == 160);
}

TEST_CASE_FIXTURE(Room,
                  "a capture that upsets the debug layer prints what it said and exits with 1" * doctest::skip(!gpu() || !listening())) {
    const auto shaders = folder / "shaders";
    files::copy(root / "shaders", shaders, files::copy_options::recursive);

    std::ofstream(shaders / "surface.slang", std::ios::binary) << upsetting(slurp(root / "shaders" / "surface.slang"));

    Named named(shaders);
    auto ran = run("scene=Room ticks=0" + small + capture("shot.png"));

    INFO(ran.complaint);
    CHECK(ran.exit == 1);
    CHECK(ran.complaint.find(upset) != std::string::npos);
    // The run got to its end, so the words are all that failed it.
    CHECK(ran.out["captures"].asList().size() == 1);
    CHECK(files::exists(folder / "shot.png"));
}

TEST_CASE_FIXTURE(Room, "three captures of the room with the debug layer on say nothing" * doctest::skip(!gpu() || !listening())) {
    auto ran = run("scene=Room ticks=2 at=0,1,2" + small + capture("shot.png"));

    CHECK(ran.exit == 0);
    CHECK(ran.complaint == "");
    CHECK(ran.out["captures"].asList().size() == 3);
}

TEST_CASE_FIXTURE(Room, "a capture over an old one leaves no half file" * doctest::skip(!gpu())) {
    const std::string asked = "scene=Room ticks=0" + small + capture("shot.png");
    REQUIRE(run(asked).exit == 0);

    std::atomic<bool> done = false;
    std::atomic<int> whole = 0, broken = 0;
    std::thread reader([&] {
        std::string bytes;
        while (!done) {
            // N keeps the handle out of the runners started meanwhile, which would otherwise hold
            // the file for as long as they run and be refused their own swap.
            const auto file = (folder / "shot.png").wstring();
            if (FILE* in = _wfsopen(file.c_str(), L"rbN", _SH_DENYNO)) {
                bytes.clear();
                char part[4096];
                for (size_t got = 0; (got = std::fread(part, 1, sizeof part, in)) > 0;) {
                    bytes.append(part, got);
                }
                std::fclose(in);
                auto decoded = orrery::platform::decode({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()});
                (decoded.ok() ? whole : broken)++;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    // Not REQUIRE, as the reader has to be joined whatever a run does.
    for (int each = 0; each < 20; each++) {
        auto ran = run(asked);
        INFO("run ", each, " exited ", ran.exit, " and said ", orrery::write(ran.err));
        CHECK(ran.exit == 0);
    }
    done = true;
    reader.join();

    CHECK(whole > 0);
    CHECK(broken == 0);
    CHECK(halves() == 0);
}

TEST_CASE_FIXTURE(Room, "a capture somebody never lets go of is busy and stays as it was" * doctest::skip(!gpu())) {
    std::ofstream(folder / "shot.png", std::ios::binary) << "old";
    Ran ran;
    {
        std::ifstream reader(folder / "shot.png", std::ios::binary);
        ran = run("scene=Room ticks=0" + small + capture("shot.png"));
    }

    CHECK(ran.exit == 1);
    CHECK(ran.out.isNull());
    CHECK(ran.err["code"] == Json("busy"));
    CHECK(slurp(folder / "shot.png") == "old");
    CHECK(halves() == 0);
}

// The card is opened when a capture is due, so a run whose camera has gone by then never opens one.
TEST_CASE_FIXTURE(Room, "a camera deleted during a linked run is notFound when its capture is due") {
    auto cache = unopened();
    Serving serving(*this);
    auto running = std::async(std::launch::async,
                              [this] { return run("scene=Room ticks=600 hub pace=real" + small + capture("shot.png") + " --maker remy"); });
    serving.await();
    serving.send("object.delete", Json::Map{{"id", camera}});

    auto ran = running.get();

    CHECK(ran.exit == 1);
    CHECK(ran.err["code"] == Json("notFound"));
    CHECK(ran.err["path"] == Json("camera"));
    CHECK_FALSE(files::exists(folder / "shot.png"));
    CHECK_FALSE(files::exists(cache));
}

TEST_CASE_FIXTURE(Room, "a linked run that starts over tells of one run's captures" * doctest::skip(!gpu())) {
    auto first = std::make_unique<Serving>(*this);
    auto running = std::async(std::launch::async, [this] {
        return run("scene=Room ticks=600 hub pace=real at=0,600" + small + capture("shot.png") + " --maker remy");
    });
    first->await();
    // Long enough for the capture at tick 0 to be in its file before the hub goes.
    const auto deadline = orrery::platform::now() + hang;
    while (!files::exists(folder / "shot-0.png") && orrery::platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    first.reset();
    Serving second(*this);
    second.await();

    auto ran = running.get();

    REQUIRE(ran.exit == 0);
    REQUIRE(ran.out["captures"].asList().size() == 2);
    CHECK(ran.out["captures"][0]["tick"] == Json(0));
    CHECK(ran.out["captures"][1]["tick"] == Json(600));
}

TEST_CASE_FIXTURE(Room, "on a machine with no GPU the runner exits with code 2 and one sentence" * doctest::skip(real())) {
    // CI asks for the software renderer, which would draw.
#pragma warning(suppress : 4996) // nothing changes the environment while it is read
    const wchar_t* set = _wgetenv(L"ORRERY_SOFTWARE");
    const std::wstring before = set ? set : L"";
    _wputenv_s(L"ORRERY_SOFTWARE", L"");

    auto ran = run("scene=Room ticks=0" + small + capture("shot.png"));
    _wputenv_s(L"ORRERY_SOFTWARE", before.c_str());

    CHECK(ran.exit == 2);
    CHECK(ran.out.isNull());
    CHECK(ran.err["code"] == Json("notFound"));
    CHECK(ran.err["path"] == Json("gpu"));
    CHECK_FALSE(files::exists(folder / "shot.png"));
}

TEST_CASE_FIXTURE(Room, "with a hub, orrery captures what the hub holds and gives its seq" * doctest::skip(!gpu())) {
    Serving serving(*this);
    const Json moved = Json::List{0.5, 0.25, -0.5};
    serving.send("object.set", Json::Map{{"id", crate}, {"path", "transform.position"}, {"value", moved}});
    // The files say what the hub holds, until one is changed behind its back.
    auto held = run("scene=Room ticks=0" + small + capture("held.png"));
    give(crate, "transform", Json::Map{{"position", Json::List{-1.0, 0.25, -0.5}}});
    auto filed = run("scene=Room ticks=0" + small + capture("filed.png"));

    auto ran = typed(shooting, folder);

    INFO(orrery::write(ran.err));
    REQUIRE(held.exit == 0);
    REQUIRE(filed.exit == 0);
    REQUIRE(ran.exit == 0);
    CHECK(ran.out["seq"] == Json(serving.hub->seq()));
    CHECK(ran.out["world"] == held.out["world"]);
    CHECK_FALSE(ran.out["world"] == filed.out["world"]);
    CHECK(apart(picture("shot.png"), picture("held.png")) <= alike);
}

TEST_CASE_FIXTURE(Room, "with no hub, orrery captures the files after the ticks asked for" * doctest::skip(!gpu())) {
    auto cache = unopened();

    auto still = typed(shooting, folder);
    give(crate, "transform", Json::Map{{"position", Json::List{-1.0, 0.25, -0.5}}});
    auto later = typed(shooting + " tick=3", folder);

    INFO(orrery::write(still.err), orrery::write(later.err));
    REQUIRE(still.exit == 0);
    REQUIRE(later.exit == 0);
    CHECK(still.out["ticks"] == Json(0));
    CHECK(later.out["ticks"] == Json(3));
    CHECK(later.out["captures"][0]["tick"] == Json(3));
    CHECK_FALSE(still.out.has("seq"));
    CHECK_FALSE(still.out["world"] == later.out["world"]);
    // The runner was told of the same cache, so it sees the environment orrery was given.
    CHECK(files::exists(cache));
}

TEST_CASE_FIXTURE(Room, "a hub.json left by a dead hub doesn't stop orrery capture" * doctest::skip(!gpu())) {
    // Held on to, so that Windows gives its ID to nobody else meanwhile.
    auto gone = orrery::platform::Program::start("C:/Windows/System32/where.exe", {});
    REQUIRE(gone.ok());
    // On a loaded laptop it has taken over ten seconds to end.
    REQUIRE(gone.value().wait(60));
    files::create_directories(folder / ".orrery");
    REQUIRE(orrery::Address{gone.value().pid(), 1, token}.write(folder).ok());

    auto ran = typed(shooting, folder);

    INFO(orrery::write(ran.err));
    CHECK(ran.exit == 0);
    CHECK(files::exists(folder / "shot.png"));
}

TEST_CASE_FIXTURE(Room, "orrery capture takes out from the folder somebody is in" * doctest::skip(!gpu())) {
    auto ran = typed(shooting, folder / "models");

    INFO(orrery::write(ran.err));
    REQUIRE(ran.exit == 0);
    const auto file = folder / "models" / "shot.png";
    CHECK(ran.out["captures"][0]["file"] == Json(orrery::platform::spell(file)));
    CHECK(files::exists(file));
    CHECK_FALSE(files::exists(folder / "shot.png"));
}

TEST_CASE_FIXTURE(Room, "orrery capture refuses by the word somebody typed") {
    const auto refused = [&](const std::string& arguments, const std::string& code, const std::string& path) {
        auto ran = typed(arguments, folder);
        INFO(arguments, " said ", orrery::write(ran.err));
        CHECK(ran.exit == 1);
        CHECK(ran.out.isNull());
        CHECK(ran.err["code"] == Json(code));
        CHECK(ran.err["path"] == Json(path));
        return ran.err;
    };

    refused("camera=Camera size=160x90 out=shot.png", "invalid", "scene");
    refused("scene=Room size=160x90 out=shot.png", "invalid", "camera");
    refused("scene=Room camera=Camera out=shot.png", "invalid", "size");
    refused("scene=Room camera=Camera size=160x90", "invalid", "out");
    refused(shooting + " colour=red", "unknown", "colour");
    refused("scene=Room camera=Camera size=160x90 out=gone/shot.png", "notFound", "out");
    refused("scene=Room camera=Camera size=160x90 out=shot.jpg", "invalid", "out");
    refused("scene=Room camera=Camera size=160x90 out=", "invalid", "out");
    refused(shooting + " tick=-1", "range", "tick");
    refused(shooting + " tick=soon", "invalid", "tick");
    // A value that reads as a number reaches the runner as it was typed.
    auto number = refused("scene=Room camera=1.50 size=160x90 out=shot.png", "notFound", "camera");
    CHECK(number["got"] == Json("1.50"));
}

TEST_CASE_FIXTURE(Room, "orrery capture starts the runner beside it and says when that one won't do") {
    const auto beside = folder / "beside";
    const auto program = beside / "orrery.exe";
    files::create_directories(beside);
    files::copy_file(root / "build" / "dev" / "orrery.exe", program);

    auto missing = typed(shooting, folder, program);
    INFO(orrery::write(missing.err));
    CHECK(missing.exit == 1);
    CHECK(missing.err["code"] == Json("notFound"));
    CHECK(missing.err["path"] == Json(orrery::platform::spell(beside / "orrery-run.exe")));

    // A program that fails in words of its own.
    files::copy_file("C:/Windows/System32/where.exe", beside / "orrery-run.exe");
    auto other = typed(shooting, folder, program);
    INFO(orrery::write(other.err));
    // where exits with 2 on an argument it can't read, and the code is passed on.
    CHECK(other.exit == 2);
    CHECK(other.out.isNull());
    CHECK(other.err["code"] == Json("invalid"));
    CHECK(other.err["path"] == Json("orrery-run"));
}

TEST_CASE_FIXTURE(Room, "with no GPU orrery capture exits with the runner's code 2" * doctest::skip(real())) {
    // CI asks for the software renderer, which would draw.
#pragma warning(suppress : 4996) // nothing changes the environment while it is read
    const wchar_t* set = _wgetenv(L"ORRERY_SOFTWARE");
    const std::wstring before = set ? set : L"";
    _wputenv_s(L"ORRERY_SOFTWARE", L"");

    auto ran = typed(shooting, folder);
    _wputenv_s(L"ORRERY_SOFTWARE", before.c_str());

    CHECK(ran.exit == 2);
    CHECK(ran.out.isNull());
    CHECK(ran.err["path"] == Json("gpu"));
    CHECK_FALSE(files::exists(folder / "shot.png"));
}

TEST_CASE_FIXTURE(Reloading, "a shader saved while a runner has reload on is drawn with no restart" * doctest::skip(!gpu())) {
    auto runner = start(36000);
    ready(runner);

    save(surface + "// saved\n");
    const Json line = next(runner);

    CHECK(line["reload"] == Json(true));
    CHECK(line["ms"].asNumber() > 0);
    CHECK_FALSE(runner.line(silence));
    CHECK_FALSE(runner.wait(0));
}

TEST_CASE_FIXTURE(Reloading, "a broken shader is named once and the runner keeps ticking" * doctest::skip(!gpu())) {
    auto runner = start(reloadTicks);
    ready(runner);

    const std::string colour = "float4(push.colour.rgb, 1)";
    std::string broken = surface;
    REQUIRE(broken.find(colour) != std::string::npos);
    broken.replace(broken.find(colour), colour.size(), "missing");
    save(broken);
    const Json said = next(runner);

    CHECK(said["reload"] == Json(false));
    CHECK(said["path"] == Json("surface.slang"));
    CHECK(said["detail"].asText().starts_with("surface.slang, line "));
    CHECK_FALSE(runner.line(silence));

    save(surface + "// mended\n");
    CHECK(next(runner)["reload"] == Json(true));

    std::string document;
    while (auto line = runner.line(openLimit)) {
        document += *line + "\n";
    }
    CHECK(runner.wait(drawLimit) == 0);
    INFO(document);
    auto ended = orrery::parse(document);
    REQUIRE(ended.ok());
    CHECK(ended.value()["ticks"] == Json(reloadTicks));
}

TEST_CASE_FIXTURE(Reloading,
                  "a reload that upsets the debug layer prints what it said and exits with 1" * doctest::skip(!gpu() || !listening())) {
    auto runner = start(reloadTicks);
    ready(runner);

    save(upsetting(surface));
    CHECK(next(runner)["reload"] == Json(true));

    // A program's errors come in the same lines as the rest.
    std::string said;
    while (auto line = runner.line(openLimit)) {
        said += *line + "\n";
    }
    INFO(said);
    CHECK(runner.wait(drawLimit) == 1);
    CHECK(said.find("\"ticks\": " + std::to_string(reloadTicks)) != std::string::npos);
    CHECK(said.find(upset) != std::string::npos);
}
