#pragma once

#include "command/command.h"
#include "hub/notices.h"
#include "hub/undo.h"
#include "project/validate.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// The one holder of a project while it's being changed. It puts every maker's commands in one order, and each is on disk
// before run returns.
class Hub {
public:
    // The schema and the migrations have to outlive the hub.
    static Result<std::unique_ptr<Hub>> open(const std::filesystem::path& workspace, const Schema& schema, const Migrations& migrations);

    // Commands::describe with the hub's own methods and params put in. It needs no project. A method, component or param
    // it doesn't know is refused as unknown.
    static Result<Json> describe(const Commands& commands, const Json& params);
    static bool writes(const Commands& commands, std::string_view method); // whether it may change the project

    Result<Json> run(const Command& command); // safe to call from any thread
    uint64_t seq() const;                     // goes up by one for each applied writing command
    uint64_t hash(Id scene) const;            // throws for a scene the hub doesn't have
    std::vector<Problem> problems() const;
    // Ends every wait in changes, and no later call waits. For whoever serves the hub, before it lets go of it.
    void release();

private:
    struct Opened {
        std::string name; // empty when its scene.json can't be read
        std::unique_ptr<World> world;
    };

    // A command as it was applied. Never altered once logged, so that changes can lay it out without the lock.
    struct Change {
        uint64_t seq;
        std::string maker, method;
        Json params;
        Id scene;
    };

    struct Committed {
        Json result; // of the first command
        Undo::Entry reverse;
    };

    // A value of one maker's that another's command is about to take away.
    struct Loss {
        std::string maker;
        Id object;
        std::string path; // a Touch's path
        Json yours;
    };

    Hub(Project project, const Schema& schema, const Migrations& migrations);

    // All of these are called with the lock held.
    Result<Json> answer(const Command& command, std::unique_lock<std::mutex>& lock, std::vector<std::shared_ptr<const Change>>& found);
    Result<Json> object(const Command& command);
    Result<Json> revert(const Command& command); // undo and redo
    Result<Json> listAll(const Command& command);
    Result<Json> createScene(const Command& command);
    Result<Json> listScenes() const;
    Result<Json> status() const;
    // Lets go of the lock while it waits, and leaves what it found in found, to be laid out without it.
    Result<Json> changes(const Json& params, std::unique_lock<std::mutex>& lock, std::vector<std::shared_ptr<const Change>>& found);
    Result<Committed> commit(Id scene, const std::vector<Command>& wanted);
    Result<Ok> store(Id scene, Id object);
    // What an object.set, object.remove or object.delete would take from other makers. Ask before commit, which changes both
    // the values and the record of who wrote them.
    std::vector<Loss> losses(const World& world, const Command& command) const;
    void tell(Id scene, const std::vector<Loss>& lost, const std::string& by); // once the command has been committed
    void append(const Command& command, Id scene);
    Result<Id> named(const Json& scene) const;
    Id holding(Id object) const; // the scene whose world has it, or empty
    bool taken(Id object) const;
    std::string place(Id scene, Id object) const; // an object's file as a Problem names it

    Project project;
    const Schema& schema;
    const Migrations& migrations;
    Commands commands;

    mutable std::mutex guard; // over everything below
    std::condition_variable arrived;
    Random ids = Random::fresh();
    std::map<Id, Opened> scenes;
    World nowhere;           // never holds anything, for apply to refuse in when no scene has what a command names
    std::vector<Id> folders; // every folder named as a scene, with a scene.json or without
    std::vector<Problem> faults;
    Notices notices;
    Undo stacks;
    std::deque<std::shared_ptr<const Change>> log;
    uint64_t latest = 0;
    bool released = false;
};

// Problems as status and orrery validate give them.
Json listed(const std::vector<Problem>& problems);

} // namespace orrery
