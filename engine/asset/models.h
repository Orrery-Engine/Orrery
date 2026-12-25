// The models one program has open, imported on a thread of their own so that asking never waits.
#pragma once

#include "asset/cache.h"
#include "asset/model.h"
#include "core/error.h"
#include "core/id.h"
#include "project/project.h"

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace orrery {

class Models {
public:
    // All three have to outlive this.
    Models(const Project& project, const Migrations& migrations, Cache& cache);

    // The model, or null until it's ready. The first ask starts the import, and this never waits.
    // The pointer is good until the next find or wait for the same ID, or until Models goes. That
    // holds for one thread asking.
    const Model* find(Id asset);

    // Waits until nothing is left to do for the model, then gives the newest one, or why the last
    // import failed. It's for a program with nothing to do until the model is there, such as a
    // capture or a test. A game's frame never calls it. The pointer is good as long as find's.
    Result<const Model*> wait(Id asset);

    // The model's source was exported again. find gives the old one until the new one is in.
    void changed(Id asset);

    // Why the last import of the model failed, or nothing. It never waits for an import and never
    // starts one. A model can have a fault and still be drawn, as one whose next export is broken
    // keeps its old model in find. So ask find first, and this only when find gives null. The fault
    // stays while the model is imported again, until an import succeeds.
    std::optional<Error> fault(Id asset) const;

    // The models that wouldn't import or came in with something left out, by ID.
    std::vector<Error> faults() const;

private:
    // What has been asked of one model and what has come of it.
    struct Entry {
        // again is a model that changed while it was being imported.
        enum class State { queued, importing, again, done };

        State state = State::queued;
        std::unique_ptr<Model> model; // what callers may be holding
        std::unique_ptr<Model> next;  // a newer one, until find or wait puts it in place
        std::optional<Error> failure; // why the last import failed
        std::string file;             // from the project's folder

        // Puts a newer model in place, and gives back the one it replaced.
        std::unique_ptr<Model> promote();
    };

    // What one import came to.
    struct Imported {
        std::string file;
        Result<Model> model;
    };

    Entry& ask(Id asset);
    void run(std::stop_token stop);
    Result<std::filesystem::path> locate(Id asset, bool relist);
    Result<Model> load(const std::filesystem::path& file, std::stop_token stop);
    Imported import(Id asset, bool relist, std::stop_token stop);
    void settle(Id asset, Imported imported);

    const Project& project;
    const Migrations& migrations;
    Cache& cache;

    // guard is held for everything down to outdated.
    mutable std::mutex guard;
    std::condition_variable_any asked;
    std::condition_variable settled;
    std::deque<Id> queue;
    std::map<Id, Entry> entries;
    bool outdated = false; // the list of models has to be read again

    std::vector<Asset> listed; // the project's models, which only the thread touches

    std::jthread thread; // last, so that it has stopped before anything it uses goes
};

} // namespace orrery
