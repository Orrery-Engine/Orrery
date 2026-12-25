// Makes the project that a benchmark measures against.

#include "bench/scene.h"
#include "core/platform.h"
#include "project/project.h"

#include <string>
#include <system_error>

namespace orrery::bench {

// The same for every run, so that two runs measure the same objects.
constexpr uint64_t seed = 16;


// Named with the process's ID, so that two runs don't share one.
Scratch::Scratch() {
    auto name = "orrery bench " + std::to_string(platform::pid());
    folder = std::filesystem::temp_directory_path() / name;

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}


// A file that won't go is left for Windows to clear out of the temporary folder.
Scratch::~Scratch() {
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}


// Gives back the scene's ID and its objects'.
Result<Level> generate(const std::filesystem::path& folder, int count) {
    Migrations migrations;
    auto project = Project::create(folder, "Bench", migrations);
    if (!project.ok()) {
        return project.error();
    }

    auto scene = project.value().addScene("Bench", migrations);
    if (!scene.ok()) {
        return scene.error();
    }

    Level level{scene.value(), {}};
    Random random(seed);

    for (int each = 0; each < count; each++) {
        Record record;
        record.id = Id::make(Id::Kind::object, random);
        record.name = "Lamp";
        record.version = migrations.latest("object");
        record.components["transform"] = Json::Map();
        record.components["light"] = Json::Map();

        auto saved = project.value().save(level.scene, record);
        if (!saved.ok()) {
            return saved.error();
        }

        level.objects.push_back(record.id);
    }

    return level;
}

} // namespace orrery::bench
