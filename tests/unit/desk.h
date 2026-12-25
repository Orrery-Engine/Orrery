// A hub on a copy of the sample project, and what the tests that drive one need around it.
#pragma once

#include "command/command.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/hub.h"
#include "project/files.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <share.h>
#include <string>

using orrery::Hub;
using orrery::Id;
using orrery::Json;
namespace files = std::filesystem;

inline const std::string room = "e_jjm925ftyp4e", door = "e_ddykaf3a78p6", lamp = "e_kk91haf11gg0";

inline std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

inline void spill(const files::path& file, const std::string& text) {
    files::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// Every file under a folder with its bytes. The .tmp that a refused swap leaves is not one of the project's files.
inline std::map<files::path, std::string> snapshot(const files::path& root) {
    std::map<files::path, std::string> found;
    for (const auto& entry : files::recursive_directory_iterator(root))
        if (entry.is_regular_file() && entry.path().extension() != ".tmp") found[entry.path()] = slurp(entry.path());
    return found;
}

// Holds a file so that nothing else can replace or delete it. It can still be read, as the hub does before it writes.
struct Pin {
    FILE* held;
    explicit Pin(const files::path& file) : held(_wfsopen(file.c_str(), L"rb", _SH_DENYWR)) { REQUIRE(held); }
    ~Pin() { fclose(held); }
};

// A crate with a lid.
inline std::string cratePrefab() {
    return R"({
  "id": "p_222222222222",
  "name": "Crate",
  "objects": {
    "e_444444444444": {
      "name": "Crate"
    },
    "e_555555555555": {
      "light": {},
      "name": "Lid",
      "parent": "e_444444444444"
    }
  },
  "root": "e_444444444444",
  "v": 1
}
)";
}

struct Desk {
    files::path folder = files::temp_directory_path() / ("orrery hub " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;
    const Id scene = Id::parse("s_8xshnvnfwaxp").value();
    std::unique_ptr<Hub> hub;

    Desk() {
        orrery::builtin(schema);
        files::remove_all(folder);
        auto sample = files::path(__FILE__).lexically_normal().parent_path().parent_path().parent_path() / "samples" / "minimal";
        files::copy(sample, folder, files::copy_options::recursive);
    }
    ~Desk() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // Each test calls this once its files are as it wants them.
    void open() { hub = std::move(Hub::open(folder, schema, migrations).value()); }

    orrery::Result<Json> call(const std::string& maker, const std::string& method, const std::string& params = "{}") {
        return hub->run({method, orrery::parse(params).value(), maker});
    }

    files::path file(const std::string& object, Id in = {}) const {
        return folder / "scenes" / (in ? in : scene).text() / "objects" / (object + ".json");
    }

    // The hash of a scene as its files hold it.
    uint64_t reloaded(Id in) const {
        auto project = orrery::Project::open(folder).value();
        orrery::World world(schema);
        const auto prefabs = orrery::readPrefabs(project, schema, migrations);
        for (const auto& record : orrery::ordered(project.read(in, schema, migrations).value()))
            REQUIRE(orrery::put(world, record, prefabs).ok());
        return orrery::hash(world);
    }

    // The scene as it is now, to replay the log into later. Call it before open.
    orrery::World replay{schema};
    orrery::Prefabs known; // the project's, and then each the log makes
    void remember() {
        auto project = orrery::Project::open(folder).value();
        known = orrery::readPrefabs(project, schema, migrations);
        for (const auto& record : orrery::ordered(project.read(scene, schema, migrations).value()))
            REQUIRE(orrery::put(replay, record, known).ok());
    }

    // The hash after every logged command for the scene has gone into what was remembered. Once only.
    uint64_t replayed() {
        orrery::Commands commands(schema, migrations, known);
        orrery::Random ids(1);
        const auto log = call("kit", "changes", R"({"since": 0})").value();
        // A prefab that came from outside has no command that can make it again, so it's read from its file. Its entry in the log
        // has no scene. One that a command made is left to the log.
        auto project = orrery::Project::open(folder).value();
        for (auto& [id, prefab] : orrery::readPrefabs(project, schema, migrations)) {
            auto makes = [&](const Json& change) {
                return change["method"] == Json("prefab.create") && change["params"]["id"] == Json(id.text()) && change["scene"] != Json();
            };
            if (std::ranges::none_of(log["changes"].asList(), makes)) known.emplace(id, std::move(prefab));
        }

        for (const auto& change : log["changes"].asList()) {
            if (change["scene"] != Json(scene.text())) continue;
            auto done = commands.apply(replay, {change["method"].asText(), change["params"], change["maker"].asText()}, ids);
            CHECK(done.ok());
            if (done.ok() && done.value().prefab) known.emplace(done.value().prefab->id, *done.value().prefab);
        }
        return orrery::hash(replay);
    }

    // The crate prefab, and an instance of it under the room. Gives the instance's lid.
    std::string crate(const std::string& box = "e_222222222222") {
        spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
        open();
        REQUIRE(call("kit", "object.create",
                     "{\"name\": \"Crate\", \"id\": \"" + box + "\", \"prefab\": \"p_222222222222\", \"parent\": \"" + room + "\"}")
                    .ok());
        return lid(box);
    }
    // The ID an instance of the crate gives its lid.
    static std::string lid(const std::string& box) {
        return orrery::derive(Id::parse(box).value(), Id::parse("e_555555555555").value()).text();
    }

    Id addScene(const std::string& name) {
        auto made = call("remy", "scene.create", "{\"name\": \"" + name + "\"}").value();
        return Id::parse(made["id"].asText()).value();
    }

    Json value(const std::string& object, const std::string& component, const std::string& field) {
        return call("kit", "object.get", "{\"id\": \"" + object + "\"}").value()[component][field];
    }
};

inline std::string idOnly(const std::string& id) { return "{\"id\": \"" + id + "\"}"; }

inline std::string setting(const std::string& id, const std::string& path, const std::string& value) {
    return "{\"id\": \"" + id + "\", \"path\": \"" + path + "\", \"value\": " + value + "}";
}
