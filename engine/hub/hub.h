#pragma once

#include "command/command.h"
#include "hub/notices.h"
#include "hub/presence.h"
#include "hub/undo.h"
#include "project/validate.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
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
    // Brings the world into line with these files, given in full or from the root. Safe to call from any thread.
    void outside(const std::vector<std::filesystem::path>& changed);
    void rescan();                 // the same for every file, for when nobody can say which changed. Takes at least 50 ms.
    uint64_t seq() const;          // goes up by one for each applied writing command
    uint64_t hash(Id scene) const; // throws for a scene the hub doesn't have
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
        std::string maker, method, title;
        Json params;
        Id scene;
        double at;     // seconds since 1970, UTC
        Json replaced; // what it took from other makers, or null when it took nothing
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

    // What the hub knows of one object file.
    struct File {
        std::optional<uint64_t> hash; // of the bytes the world agrees with, and none when that's no file
        unsigned stamp = 0;           // goes up each time the hub writes or erases it
        bool broken = false;          // the world couldn't take what's there, so it's looked at again whatever its bytes
    };

    using Hashes = std::map<std::string, std::optional<uint64_t>>; // by file, as Problem::file spells it

    Hub(Project project, const Schema& schema, const Migrations& migrations);

    // All of these are called with the lock held.
    Result<Json> answer(const Command& command, std::unique_lock<std::mutex>& lock);
    Result<Json> object(const Command& command);
    Result<Json> revert(const Command& command); // undo and redo
    Result<Json> listAll(const Command& command);
    Result<Json> createScene(const Command& command);
    Result<Json> listScenes() const;
    Result<Json> history(const std::string& maker) const;
    // Lets go of the lock while it lays the answer out, and gives it back held.
    Result<Json> readScene(const Command& command, std::unique_lock<std::mutex>& lock);
    Result<Json> status() const;
    Result<Json> present(const Command& command);         // the four presence methods
    Result<Ok> place(const Command& command, double now); // keeps what presence.tell says, or none of it
    // Lets go of the lock while it waits and while it lays the list out, and gives it back held.
    Result<Json> changes(const Command& command, std::unique_lock<std::mutex>& lock);
    Result<Committed> commit(Id scene, const std::vector<Command>& wanted, const Json& took);
    void unapply(World& world, const std::vector<Applied>& done); // takes back what went into the world, last first
    // Takes the next seq. took is what replaced made of the command's losses, and called is its title.
    void record(Id scene, const Command& command, const Applied& applied, const Json& took, const std::string& called);
    Result<Ok> unchanged(Id scene, Id object); // busy when the object's file isn't what the world agrees with
    Result<Ok> store(Id scene, Id object);
    // What an object.set, object.move, object.remove or object.delete would take from other makers.
    // Ask before commit, which changes both the values and the record of who wrote them.
    std::vector<Loss> losses(const World& world, const Command& command) const;
    void tell(Id scene, const std::vector<Loss>& lost, const std::string& by); // once the command has been committed
    // A command's losses as changes gives them.
    static Json replaced(const std::vector<Loss>& lost);
    void append(const Command& command, Id scene, const Json& took, const std::string& called);
    Result<Id> named(const Json& scene) const;
    Id holding(Id object) const; // the scene whose world has it, or empty
    // Whether a file has the ID, or a world other than that of the scene besides.
    bool taken(Id object, Id besides = {}) const;
    std::string place(Id scene, Id object) const; // an object's file as a Problem names it
    std::string owner(Id object) const;           // the file of whatever has an ID
    // The stale refusal, when this prefab's file, or that of an instance the command would write, no longer matches.
    std::optional<Error> outdated(Id prefab) const;
    std::optional<Error> outdated(const World& world, const Command& command) const;

    // These are in outside.cpp. reconcile takes the lock itself, and the rest are called with it held.
    void reconcile(const std::vector<Project::Document>& documents, std::set<std::filesystem::path> pending, const Hashes* first);
    void review(const Project::Document& document);
    void reviewPrefab(const std::filesystem::path& path); // from the root
    // Each takes in what one object file now says, and says whether that changed anything. again gets the files to look at.
    bool accept(const std::filesystem::path& path, const Entry& entry, std::set<std::filesystem::path>& again);
    bool drop(const std::filesystem::path& path, const Entry& entry, std::set<std::filesystem::path>& again);
    // All of the commands or, with the world as it was, none.
    Result<std::vector<Applied>> apply(World& world, const std::vector<Command>& wanted);
    Result<Ok> adopt(Id scene, const std::vector<Command>& wanted, std::set<std::filesystem::path>& again);
    void list(const std::string& file, std::vector<Problem> found);   // in place of what was listed for the file
    void refuse(const std::string& file, std::vector<Problem> found); // lists it as one the world couldn't take

    Project project;
    const Schema& schema;
    const Migrations& migrations;
    Prefabs prefabs; // each as it was first read or made, and none changes until the hub is started again
    Commands commands;
    // This hub's name, given beside seq, as every hub counts from 0. It's no secret. The letters in
    // front keep orrery from reading it as a number.
    const std::string self = std::format("hub_{:08x}", Random::fresh().next());

    std::mutex reconciling;   // one outside or rescan at a time, so that an older read never lands on a newer one
    mutable std::mutex guard; // over everything below
    std::condition_variable arrived;
    Random ids = Random::fresh();
    std::map<Id, Opened> scenes;
    World nowhere;           // never holds anything, for apply to refuse in when no scene has what a command names
    std::vector<Id> folders; // every folder named as a scene, with a scene.json or without
    std::vector<Problem> faults;
    Notices notices;
    Undo stacks;
    Presence presence;
    std::map<std::string, File> known; // object files, by name as Problem::file spells them
    std::deque<std::shared_ptr<const Change>> log;
    uint64_t latest = 0;
    bool released = false;
};

// Problems as status and orrery validate give them.
Json listed(const std::vector<Problem>& problems);

} // namespace orrery
