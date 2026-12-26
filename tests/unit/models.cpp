#include "asset/models.h"

#include "asset/gltf.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using orrery::Cache;
using orrery::Id;
using orrery::Model;
using orrery::Models;
using orrery::Project;

namespace platform = orrery::platform;
namespace disk = std::filesystem;

// The longest a model is waited for, which only a hang reaches.
constexpr double limit = 60;

// Nodes using the box's mesh in a model that takes long enough to import for a test to get in while
// it's at it.
constexpr int large = 200000;


static disk::path sample(const char* name) {
    auto folder = disk::path(__FILE__).parent_path();
    return folder / "models" / name;
}


// Without the carriage returns a checkout on Windows may add, as tests change these by their lines.
static std::string slurp(const disk::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::erase(text, '\r');

    return text;
}


static std::string change(std::string text, const std::string& from, const std::string& to) {
    size_t at = text.find(from);
    REQUIRE(at != std::string::npos);

    return text.replace(at, from.size(), to);
}


// The box, which starts at x -0.5.
static std::string box() { return slurp(sample("box.gltf")); }


// The box two metres along x, which starts at 1.5.
static std::string moved() { return slurp(sample("moved.gltf")); }


// A box of its own bytes, so that it has its own bake.
static std::string numbered(int number) {
    std::string node = "{\"mesh\":0,\"translation\":[" + std::to_string(number) + ",0,0]}";
    return change(box(), "{\"mesh\":0}", node);
}


static std::string copies(int count) {
    std::string nodes = "{\"mesh\":0}";
    std::string roots = "0";
    for (int node = 1; node < count; node++) {
        nodes += ",{\"mesh\":0}";
        roots += "," + std::to_string(node);
    }

    std::string text = change(box(), "{\"mesh\":0}", nodes);
    return change(text, "{\"nodes\":[0]}", "{\"nodes\":[" + roots + "]}");
}


static disk::path fresh() {
    static int made = 0;
    // One folder and none around it, so that deleting it leaves nothing.
    auto own = "orrery models " + std::to_string(platform::pid()) + " " + std::to_string(made++);
    auto root = disk::temp_directory_path() / own;
    disk::remove_all(root);
    disk::create_directories(root);

    return root;
}


namespace {

// A project of a test's own, with a cache that's its own too unless it's given one.
struct Scratch {
    disk::path root = fresh();
    disk::path folder = root / "project";
    disk::path kept = root / "cache";
    orrery::Migrations migrations;
    Project project = Project::create(folder, "Test", migrations).value();
    Cache cache{kept};
    orrery::Random random{1};

    Scratch() { disk::create_directories(folder / "models"); }

    ~Scratch() {
        std::error_code ignored;
        disk::remove_all(root, ignored);
    }

    void write(const std::string& name, const std::string& bytes) const {
        auto file = folder / "models" / name;
        disk::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << bytes;
    }

    Id add(const std::string& name, const std::string& bytes) {
        write(name, bytes);
        Id id = Id::make(Id::Kind::asset, random);
        REQUIRE(project.addAsset({id, "models/" + name}).ok());

        return id;
    }

    // How many bakes the cache holds.
    int bakes() const {
        std::error_code missing;
        int files = 0;
        for (const auto& entry : disk::directory_iterator(kept, missing)) {
            files += entry.path().extension() == ".tmp" ? 0 : 1;
        }

        return files;
    }
};


// A junction, taken away again when this goes, so that cleaning the folder up can't follow it.
struct Junction {
    disk::path link;

    Junction(disk::path at, disk::path target) : link(at) {
        std::wstring from = at.make_preferred().native();
        std::wstring to = target.make_preferred().native();
        auto command = L"mklink /J \"" + from + L"\" \"" + to + L"\" >nul";
        REQUIRE(_wsystem(command.c_str()) == 0);
    }

    ~Junction() {
        std::error_code ignored;
        disk::remove(link, ignored);
    }
};

} // namespace


// The model wait gives, which has to be one.
static const Model& waited(Models& models, Id id) {
    auto model = models.wait(id);
    if (!model.ok()) {
        FAIL(model.error().detail);
    }

    REQUIRE(model.value() != nullptr);

    return *model.value();
}


static void checkRefused(Models& models, Id id, const char* code, const std::string& path) {
    auto model = models.wait(id);
    REQUIRE_FALSE(model.ok());

    CHECK(model.error().code == code);
    CHECK(model.error().path == path);
}


TEST_CASE_FIXTURE(Scratch, "asking for a model returns at once and the model arrives") {
    Id id = add("box.gltf", box());
    Models models(project, migrations, cache);

    CHECK(models.find(id) == nullptr);

    double deadline = platform::now() + limit;
    const Model* model = nullptr;
    while (!model && platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        model = models.find(id);
    }

    REQUIRE(model != nullptr);
    CHECK(model->vertices.size() == 24);
    CHECK(models.faults().empty());
}


TEST_CASE("a second workspace finds the first one's bake") {
    Scratch first;
    Id one = first.add("box.gltf", box());
    Models models(first.project, first.migrations, first.cache);
    CHECK(waited(models, one).box.least.x == -0.5);
    CHECK(first.bakes() == 1);

    // Another model under the box's key, so that a second bake can't pass for a find.
    auto opened = orrery::Gltf::open(first.folder / "models/box.gltf");
    auto other = orrery::import(sample("moved.gltf"));
    REQUIRE(opened.ok());
    REQUIRE(other.ok());
    REQUIRE(first.cache.keep(opened.value().key(), orrery::pack(other.value())).ok());

    Scratch second;
    Id two = second.add("box.gltf", box());
    Models others(second.project, second.migrations, first.cache);

    CHECK(waited(others, two).box.least.x == 1.5);
    CHECK(first.bakes() == 1);
}


TEST_CASE_FIXTURE(Scratch, "a model exported again keeps drawing the old one "
                           "until the new one is in") {
    Id id = add("box.gltf", box());
    Models models(project, migrations, cache);
    waited(models, id);

    write("box.gltf", moved());
    models.changed(id);

    double deadline = platform::now() + limit;
    float least = -0.5f;
    while (least != 1.5f && platform::now() < deadline) {
        const Model* model = models.find(id);
        REQUIRE(model != nullptr);
        least = float(model->box.least.x);
        REQUIRE((least == -0.5f || least == 1.5f));
    }

    CHECK(least == 1.5f);
}


TEST_CASE_FIXTURE(Scratch, "the model find gave stays whole while a newer one is baked") {
    Id id = add("box.gltf", box());
    Id behind = add("behind.gltf", numbered(5));
    Models models(project, migrations, cache);
    waited(models, id);
    const Model* old = models.find(id);

    write("box.gltf", moved());
    models.changed(id);

    // The thread takes them in order, so the new box is in once the one behind it is.
    waited(models, behind);

    CHECK(old->vertices.size() == 24);
    CHECK(old->box.least.x == -0.5);
    CHECK(models.find(id)->box.least.x == 1.5);
}


TEST_CASE_FIXTURE(Scratch, "a model that won't import is listed once and asked for no more") {
    Id id = add("notes.glb", "not a model");
    Models models(project, migrations, cache);

    checkRefused(models, id, "invalid", "models/notes.glb");
    CHECK(models.find(id) == nullptr);

    // Nothing has said it changed, so a good file in its place isn't read.
    write("notes.glb", slurp(sample("box.gltf")));
    CHECK(models.find(id) == nullptr);
    checkRefused(models, id, "invalid", "models/notes.glb");

    REQUIRE(models.faults().size() == 1);
    CHECK(models.faults()[0].path == "models/notes.glb");
}


TEST_CASE_FIXTURE(Scratch, "a model with a skin and a clip has one fault "
                           "saying both were left out") {
    Id id = add("skinned.gltf", slurp(sample("skinned.gltf")));
    Models models(project, migrations, cache);

    waited(models, id);

    auto faults = models.faults();
    REQUIRE(faults.size() == 1);
    CHECK(faults[0].code == "unknown");
    CHECK(faults[0].path == "models/skinned.gltf");
    CHECK(faults[0].detail == "1 skin and 1 clip were left out.");
}


TEST_CASE_FIXTURE(Scratch, "faults are listed in order of ID, however the models were asked for") {
    Id one = add("one.glb", "not a model");
    Id two = add("two.glb", "not a model");
    Models models(project, migrations, cache);

    Id lower = std::min(one, two);
    Id higher = std::max(one, two);
    CHECK_FALSE(models.wait(higher).ok());
    CHECK_FALSE(models.wait(lower).ok());

    auto faults = models.faults();
    REQUIRE(faults.size() == 2);
    CHECK(faults[0].path == (lower == one ? "models/one.glb" : "models/two.glb"));
}


TEST_CASE_FIXTURE(Scratch, "a second export that's broken leaves the old model until a good one") {
    Id id = add("box.gltf", box());
    Models models(project, migrations, cache);
    waited(models, id);

    write("box.gltf", "half a file");
    models.changed(id);

    checkRefused(models, id, "invalid", "models/box.gltf");
    REQUIRE(models.find(id) != nullptr);
    CHECK(models.find(id)->box.least.x == -0.5);
    CHECK(models.fault(id).has_value());
    REQUIRE(models.faults().size() == 1);
    CHECK(models.faults()[0].path == "models/box.gltf");

    write("box.gltf", moved());
    models.changed(id);

    CHECK(waited(models, id).box.least.x == 1.5);
    CHECK(models.faults().empty());
}


TEST_CASE_FIXTURE(Scratch, "two files with one ID are both named and neither is imported") {
    Id id = add("box.gltf", box());
    Models models(project, migrations, cache);
    waited(models, id);

    write("copy.gltf", moved());
    write("copy.gltf.json", slurp(folder / "models/box.gltf.json"));
    models.changed(id);

    auto model = models.wait(id);
    REQUIRE_FALSE(model.ok());
    CHECK(model.error().code == "taken");
    CHECK(model.error().path == "models/box.gltf");
    CHECK(model.error().detail.find("models/box.gltf and models/copy.gltf") == 0);
    CHECK(models.find(id)->box.least.x == -0.5);
    CHECK(bakes() == 1);
}


TEST_CASE_FIXTURE(Scratch, "an ID no model has is notFound, until a model is added with it") {
    Models models(project, migrations, cache);
    Id stranger = Id::make(Id::Kind::asset, random);

    checkRefused(models, stranger, "notFound", stranger.text());

    // Added after the list was read, so asking for it has to read the list again.
    Id added = add("box.gltf", box());
    waited(models, added);
}


TEST_CASE_FIXTURE(Scratch, "a model whose source has gone is notFound with its file") {
    Id id = add("box.gltf", box());
    disk::remove(folder / "models/box.gltf");
    Models models(project, migrations, cache);

    checkRefused(models, id, "notFound", "models/box.gltf");
}


TEST_CASE_FIXTURE(Scratch, "a model moved since the list was read is found where it is now") {
    Id first = add("box.gltf", box());
    Id second = add("other.gltf", moved());
    Models models(project, migrations, cache);
    waited(models, first);

    disk::create_directories(folder / "models/sub");
    for (const char* name : {"other.gltf", "other.gltf.json"}) {
        disk::rename(folder / "models" / name, folder / "models/sub" / name);
    }

    CHECK(waited(models, second).box.least.x == 1.5);
}


TEST_CASE_FIXTURE(Scratch, "a model changed before anybody asked "
                           "is read when it's first asked for") {
    Id id = add("box.gltf", box());
    Id other = add("other.gltf", numbered(5));
    Models models(project, migrations, cache);

    models.changed(id);
    waited(models, other);
    CHECK(bakes() == 1);

    write("box.gltf", moved());
    CHECK(waited(models, id).box.least.x == 1.5);
}


TEST_CASE_FIXTURE(Scratch, "a model changed while it waits its turn arrives as the newest file") {
    Id slow = add("large.gltf", copies(large));
    Id id = add("box.gltf", box());
    Models models(project, migrations, cache);

    models.find(slow);
    models.find(id);
    write("box.gltf", moved());
    models.changed(id);

    CHECK(waited(models, id).box.least.x == 1.5);
}


TEST_CASE_FIXTURE(Scratch, "a model changed while it's being imported arrives as the newest file") {
    Id first = add("first.gltf", numbered(5));
    Id id = add("large.gltf", copies(large));
    Models models(project, migrations, cache);

    models.find(first);
    models.find(id);
    waited(models, first);

    // The thread is on the large one now, which takes it seconds. The pause lets it read the file
    // first, and the test passes wherever the change lands.
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    write("large.gltf", box());
    models.changed(id);

    CHECK(waited(models, id).vertices.size() == 24);
}


TEST_CASE_FIXTURE(Scratch, "a cache entry with rubbish in it is made again") {
    Id id = add("box.gltf", box());
    auto opened = orrery::Gltf::open(folder / "models/box.gltf");
    REQUIRE(opened.ok());
    std::vector<uint8_t> rubbish{1, 2, 3};
    REQUIRE(cache.keep(opened.value().key(), rubbish).ok());
    Models models(project, migrations, cache);

    CHECK(waited(models, id).vertices.size() == 24);

    auto entry = cache.find(opened.value().key());
    REQUIRE(entry.ok());
    CHECK(orrery::unpack(entry.value()).ok());
}


TEST_CASE_FIXTURE(Scratch, "a bake with a number that isn't finite is made again") {
    Id id = add("box.gltf", box());
    auto opened = orrery::Gltf::open(folder / "models/box.gltf");
    REQUIRE(opened.ok());

    auto spoiled = orrery::import(folder / "models/box.gltf");
    REQUIRE(spoiled.ok());
    spoiled.value().vertices[0].position[0] = std::numeric_limits<float>::quiet_NaN();
    REQUIRE(cache.keep(opened.value().key(), orrery::pack(spoiled.value())).ok());

    Models models(project, migrations, cache);

    CHECK(waited(models, id).vertices[0].position[0] == 0.5f);
}


TEST_CASE_FIXTURE(Scratch, "a model still arrives when the cache folder can't be made") {
    Id id = add("box.gltf", box());
    std::ofstream(kept) << "a file where the folder goes";
    Models models(project, migrations, cache);

    CHECK(waited(models, id).vertices.size() == 24);
    CHECK(models.faults().empty());
}


TEST_CASE_FIXTURE(Scratch, "two programs on one project and one cache both get every model") {
    std::vector<Id> ids;
    for (int number = 0; number < 20; number++) {
        ids.push_back(add(std::to_string(number) + ".gltf", numbered(number)));
    }

    Models one(project, migrations, cache);
    Models other(project, migrations, cache);
    for (Id id : ids) {
        one.find(id);
        other.find(id);
    }

    for (Id id : ids) {
        waited(one, id);
        waited(other, id);
    }

    CHECK(bakes() == 20);
}


TEST_CASE_FIXTURE(Scratch, "closing with an import half done ends without waiting for the rest") {
    constexpr int asked = 300;
    std::vector<Id> ids;
    for (int number = 0; number < asked; number++) {
        ids.push_back(add(std::to_string(number) + ".gltf", numbered(number)));
    }

    {
        Models models(project, migrations, cache);
        for (Id id : ids) {
            models.find(id);
        }
    }

    CHECK(bakes() < asked);
}


TEST_CASE_FIXTURE(Scratch, "a folder swapped for a junction after the list was read is refused") {
    Id first = add("box.gltf", box());
    Id second = add("sub/other.gltf", moved());
    Models models(project, migrations, cache);
    waited(models, first);

    disk::rename(folder / "models/sub", root / "outside");
    Junction junction(folder / "models/sub", root / "outside");

    checkRefused(models, second, "invalid", "models/sub");
    CHECK(bakes() == 1);
}


TEST_CASE_FIXTURE(Scratch, "a model whose source became a file link is refused") {
    Id id = add("box.gltf", box());
    std::ofstream(root / "outside.gltf", std::ios::binary) << moved();
    disk::remove(folder / "models/box.gltf");

    std::error_code refused;
    disk::create_symlink(root / "outside.gltf", folder / "models/box.gltf", refused);
    if (refused) {
        MESSAGE("NOT CHECKED: Windows wouldn't make a file link: " << refused.message());
        return;
    }

    Models models(project, migrations, cache);
    auto model = models.wait(id);
    REQUIRE_FALSE(model.ok());

    CHECK(model.error().code == "invalid");
    CHECK(model.error().path == "models/box.gltf");
    // The importer refuses a link too, in other words, so these are the project's.
    CHECK(model.error().detail.find("is a link to somewhere else") != std::string::npos);
}


TEST_CASE_FIXTURE(Scratch, "a drawn model stays when its folder is swapped for a junction") {
    Id id = add("sub/box.gltf", box());
    Models models(project, migrations, cache);
    waited(models, id);

    disk::rename(folder / "models/sub", root / "outside");
    Junction junction(folder / "models/sub", root / "outside");
    models.changed(id);

    // The list is read again and leaves the folder out, so no model is found under the ID.
    checkRefused(models, id, "notFound", id.text());
    REQUIRE(models.find(id) != nullptr);
    CHECK(models.find(id)->box.least.x == -0.5);
    CHECK(models.faults().size() == 1);
}


TEST_CASE_FIXTURE(Scratch, "a model that imported has no fault") {
    Id id = add("box.gltf", box());
    Models models(project, migrations, cache);
    waited(models, id);

    CHECK_FALSE(models.fault(id).has_value());
}


TEST_CASE_FIXTURE(Scratch, "a model still importing has no fault") {
    Id id = add("large.gltf", copies(large));
    Models models(project, migrations, cache);

    CHECK_FALSE(models.fault(id).has_value());
    models.find(id);
    CHECK_FALSE(models.fault(id).has_value());
}


TEST_CASE_FIXTURE(Scratch, "a model that won't import has a fault with its code and file") {
    Id id = add("notes.glb", "not a model");
    Models models(project, migrations, cache);
    CHECK_FALSE(models.wait(id).ok());

    auto fault = models.fault(id);
    REQUIRE(fault.has_value());
    CHECK(fault->code == "invalid");
    CHECK(fault->path == "models/notes.glb");
}


TEST_CASE_FIXTURE(Scratch, "a failed model keeps its fault until an import succeeds") {
    Id slow = add("large.gltf", copies(large));
    Id id = add("box.gltf", "half a file");
    Models models(project, migrations, cache);
    CHECK_FALSE(models.wait(id).ok());

    // Behind the large one, so the model is still waiting to be imported again when it's asked.
    models.find(slow);
    models.changed(id);
    CHECK(models.fault(id).has_value());

    write("box.gltf", box());
    models.changed(id);
    waited(models, id);
    CHECK_FALSE(models.fault(id).has_value());
}
