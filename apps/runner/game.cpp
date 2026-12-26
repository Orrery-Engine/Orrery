// Makes a game, from the scene's files or from what a hub holds.

#include "game.h"

#include "core/hash.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "project/files.h"
#include "project/project.h"
#include "sim/sample.h"

namespace orrery::runner {

Result<Id> named(const Project& project, const std::string& scene, const Migrations& migrations) {
    std::vector<Id> found;
    for (const auto& each : project.scenes(migrations)) {
        if (each.id.text() == scene) return each.id;
        if (each.name == scene) found.push_back(each.id);
    }
    if (found.empty()) return Error{"notFound", "scene", "No scene has that ID or name. scene.list gives them.", "", scene};
    if (found.size() > 1) return Error{"invalid", "scene", "More than one scene has that name. Use the scene's ID.", "a scene's ID", scene};
    return found.front();
}

// A game with nothing in its world yet, its components registered and its settings checked.
static std::unique_ptr<Game> blank(const Project& project, Replay replay, bool sampled, const Migrations& migrations) {
    const Json settings = project.settings("simulation", migrations);
    const auto rate = static_cast<int>(settings["tickRate"].asInt());

    auto game = std::make_unique<Game>(migrations, std::move(replay), rate);
    builtin(game->schema);
    if (sampled) {
        sample(game->schema, game->sim);
    }

    game->problems = checkSettings(project, "simulation", migrations);
    return game;
}


Result<std::unique_ptr<Game>> load(const Project& project, Replay replay, bool sampled, const Migrations& migrations) {
    auto game = blank(project, std::move(replay), sampled, migrations);
    // After the components are registered, or a prefab that has one of them would be left out as broken.
    game->prefabs = readPrefabs(project, game->schema, migrations);

    const auto scene = game->recording.scene;
    auto loaded = gather(project, scene, game->schema, migrations, game->prefabs);
    game->problems.insert(game->problems.begin(), loaded.problems.begin(), loaded.problems.end());
    for (const auto& record : ordered(std::move(loaded.records))) {
        auto added = put(game->world, record, game->prefabs);
        if (added.ok()) continue;
        const auto& refusal = added.error();
        auto file = project.file(scene, record.id).lexically_relative(project.root());
        game->problems.push_back({platform::spell(file.generic_wstring()), 0, refusal.code, refusal.path, refusal.detail});
    }
    return game;
}


Result<std::unique_ptr<Game>> join(const Project& project, Replay replay, bool sampled, const Start& from,
                                   const std::vector<Problem>& unloaded, const Migrations& migrations) {
    auto game = blank(project, std::move(replay), sampled, migrations);
    game->problems.insert(game->problems.begin(), unloaded.begin(), unloaded.end());

    auto filled = fill(game->world, from.objects, migrations);
    if (!filled.ok()) {
        return filled.error();
    }

    game->seq = from.seq;
    game->recording.start = hex(hash(game->world));
    return game;
}

} // namespace orrery::runner
