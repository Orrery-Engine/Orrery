// What a test that needs a graphics card asks: whether there is one, and whether anything was said.
// And the project, the models and the renderer a test draws with.
#pragma once

#include "asset/models.h"
#include "core/platform.h"
#include "core/random.h"
#include "describe/builtin.h"
#include "project/prefab.h"
#include "project/project.h"
#include "render/direct3d.h"
#include "window/window.h"
#include "world/world.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using orrery::Cache;


// Which of these cards open takes, when each already says whether it traces rays.
inline orrery::Result<size_t> chosen(std::span<const orrery::render::Gpu> cards, bool software) {
    auto known = [&](size_t index) { return cards[index].traces; };
    return orrery::render::direct3d::choose(cards, software, known);
}


// Whether a renderer can open here. Asked once, as doctest calls it for every test before main.
inline bool gpu() {
    using namespace orrery::render;
    static const bool here = chosen(gpus(), false).ok();
    return here;
}


// Whether a window can open here, having first asked SDL to leave a test's window behind the rest,
// as one in front takes the keyboard from whoever is typing. Every skip that needs a window asks
// this, before main. SDL copies the environment once, when possible starts it, so the setting is
// made here, ahead of that, whichever file's skip comes first.
inline bool screen() {
    _putenv_s("SDL_WINDOW_ACTIVATE_WHEN_SHOWN", "0");
    return orrery::window::Window::possible();
}


// Whether the debug layer was asked for. Without it nothing is heard of what a close left alive.
inline bool listening() { return orrery::render::direct3d::listening(); }


// Fails the test holding it if Direct3D's debug layer or NVRHI's validation said anything. Declare
// it ahead of every renderer, so that they're closed by the time it looks.
struct Quiet {
    ~Quiet() {
        for (const auto& message : orrery::render::direct3d::said()) {
            FAIL_CHECK(message);
        }
    }
};


// The repository's own folder, which the tests are two folders down in.
inline std::filesystem::path repository() {
    auto here = std::filesystem::path(__FILE__).parent_path();
    return here.parent_path().parent_path();
}


// A file's bytes.
inline std::string slurp(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in);
    return std::string(std::istreambuf_iterator<char>(in), {});
}


// A folder of this run's own under the temporary one, taken away when the run ends.
struct Temporary {
    std::filesystem::path path;

    explicit Temporary(const std::wstring& name) {
        auto process = std::to_wstring(orrery::platform::pid());
        path = std::filesystem::temp_directory_path() / (name + L" " + process);
        std::filesystem::remove_all(path);
    }

    ~Temporary() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};


// Names the folder of shaders in ORRERY_SHADERS while it lasts, or unsets it for an empty path, and
// then puts back what was there.
struct Named {
    std::wstring before;

    explicit Named(const std::filesystem::path& folder) {
        size_t length = 0;
        _wgetenv_s(&length, nullptr, 0, L"ORRERY_SHADERS");

        if (length > 0) {
            before.resize(length);
            _wgetenv_s(&length, before.data(), before.size(), L"ORRERY_SHADERS");
            before.pop_back();
        }

        _wputenv_s(L"ORRERY_SHADERS", folder.c_str());
    }

    ~Named() { _wputenv_s(L"ORRERY_SHADERS", before.c_str()); }
};


// The cache most tests share, so that each shader and model is made once for the whole run.
inline Cache& shared() {
    static const Temporary folder(L"orrery gpu cache");
    static Cache cache(folder.path);
    return cache;
}


// A project of a test's own with the models in it, and a world to put objects in. Declare it ahead
// of the renderer, which holds on to its models.
struct Level {
    Temporary folder{L"orrery gpu level"};
    orrery::Schema schema;
    orrery::World world{schema};
    orrery::Migrations migrations;
    orrery::Project project;
    orrery::Models models{project, migrations, shared()};
    orrery::Random random{21};

    // A new, empty project, or the one in a folder that's there already.
    explicit Level(const std::filesystem::path& existing = {}) : project(opened(existing)) {}

    orrery::Project opened(const std::filesystem::path& existing) {
        orrery::builtin(schema);

        if (!existing.empty()) {
            auto found = orrery::Project::open(existing);
            REQUIRE(found.ok());
            return found.value();
        }

        std::filesystem::create_directories(folder.path / "models");
        auto made = orrery::Project::create(folder.path, "Test", migrations);
        REQUIRE(made.ok());
        return made.value();
    }

    // Writes a model into the project and waits until it's in.
    orrery::Id model(const std::string& name, const std::string& gltf) {
        auto id = added(name, gltf);
        REQUIRE(models.wait(id).ok());
        return id;
    }

    // Writes a model into the project. Nobody has asked for it, so its import hasn't begun.
    orrery::Id added(const std::string& name, const std::string& gltf) {
        std::ofstream(folder.path / "models" / name, std::ios::binary) << gltf;

        auto id = orrery::Id::make(orrery::Id::Kind::asset, random);
        auto listed = project.addAsset({id, "models/" + name});
        REQUIRE(listed.ok());
        return id;
    }

    // Puts the one scene of an existing project in the world, with every model in, and gives back
    // its camera.
    orrery::Id load() {
        auto scenes = project.scenes(migrations);
        REQUIRE(scenes.size() == 1);
        auto records = project.read(scenes[0].id, schema, migrations);
        REQUIRE(records.ok());

        orrery::Id camera;
        for (const auto& record : records.value()) {
            REQUIRE(orrery::put(world, record, {}).ok());
            if (const orrery::Mesh* mesh = world.read<orrery::Mesh>(record.id)) {
                REQUIRE(models.wait(mesh->model).ok());
            }
            if (world.read<orrery::Camera>(record.id)) {
                camera = record.id;
            }
        }

        return camera;
    }

    // The room's box in red.
    orrery::Id red() {
        auto text = slurp(repository() / "tests/gpu/models/red.gltf");
        return model("red.gltf", text);
    }

    // The room's box, which is light grey.
    orrery::Id grey() {
        auto text = slurp(repository() / "samples/room/models/box.gltf");
        return model("box.gltf", text);
    }

    // Puts an object with a model in the world.
    orrery::Id box(orrery::Id model, // empty for a mesh with none
                   const orrery::Transform& transform, orrery::Id parent = {}, orrery::Id id = {}) {
        if (!id) {
            id = orrery::Id::make(orrery::Id::Kind::object, random);
        }
        REQUIRE(world.create(id, "box", parent).ok());
        REQUIRE(world.add(id, "transform").ok());
        REQUIRE(world.add(id, "mesh").ok());

        *world.edit<orrery::Transform>(id) = transform;
        world.edit<orrery::Mesh>(id)->model = model;
        return id;
    }
};


// Opens a renderer over a level's models, with the shaders the build put beside the program.
inline auto opened(Level& level, Cache& cache = shared()) {
    using orrery::render::Renderer;
    return Renderer::open(level.models, cache);
}


// Writes a picture as a PNG at this path from the repository's root, for a person to look at.
inline void save(const orrery::Picture& picture, const std::filesystem::path& where) {
    auto file = orrery::platform::encode(picture);
    REQUIRE(file.ok());

    auto path = repository() / where;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    auto bytes = reinterpret_cast<const char*>(file.value().data());
    out.write(bytes, std::streamsize(file.value().size()));
    CHECK(out.good());
}


// The red, green and blue of one pixel.
inline std::vector<int> colour(const orrery::Picture& picture, int x, int y) {
    auto at = size_t(y * picture.width + x) * 4;
    return {picture.pixels[at], picture.pixels[at + 1], picture.pixels[at + 2]};
}
