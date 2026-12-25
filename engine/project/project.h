#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"
#include "project/files.h"
#include "project/migrate.h"
#include "project/prefab.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

struct Scene {
    Id id;
    std::string name; // empty when its scene.json can't be read
};

// A model's source file, from the root with forward slashes, and the ID that stays with it.
struct Asset {
    Id id;
    std::filesystem::path file;
};


// A scene's object files by name, each from the root. A link among them isn't to be read, so it's a
// refusal here, made when the folder was listed.
struct Objects {
    std::vector<std::filesystem::path> files;
    std::vector<Error> links;
};


// Whether the name ends as a model's does, in capitals or not.
bool isModel(const std::filesystem::path& file);


// A project on disk, as a folder of small files. Every file is written beside its target and swapped in, so a program killed
// partway leaves the old file or the new one. The path in an Error is relative to the root, with forward slashes. Opening
// and reading never change the disk. Nothing is read, written or deleted through a link or a junction below the root: that's
// refused as invalid with the link in path, and what gives back no Result acts as though nothing were there.
class Project {
public:
    // Refuses with taken when a file it would write is there already.
    static Result<Project> create(const std::filesystem::path& root, std::string name, const Migrations& migrations);
    static Result<Project> open(const std::filesystem::path& root);

    const std::filesystem::path& root() const { return base; }
    std::vector<Scene> scenes(const Migrations& migrations) const; // sorted by ID
    Result<Id> addScene(std::string name, const Migrations& migrations);
    // Sorted by ID. Fails on the first invalid file by name, with where in it at the front of detail.
    Result<std::vector<Record>> read(Id scene, const Schema& schema, const Migrations& migrations) const;
    Result<Ok> save(Id scene, const Record& record);
    Result<Ok> erase(Id scene, Id object);
    std::filesystem::path file(Id scene, Id object) const;
    std::vector<Id> prefabs() const; // the IDs that have a file, sorted
    // Refuses a file whose id isn't the one it's named by.
    Result<Prefab> prefab(Id id, const Schema& schema, const Migrations& migrations) const;
    Result<Ok> savePrefab(const Prefab& prefab);
    Result<Ok> erasePrefab(Id id);
    // The models that have an ID, by ID and then by file. One whose source has gone is still listed,
    // as its ID is still taken. A small file that can't be read is passed over.
    std::vector<Asset> assets(const Migrations& migrations) const;
    // Writes the small file beside the source, which holds the ID.
    Result<Ok> addAsset(const Asset& asset);
    // Removes the small file and leaves the source. Fine when there's none.
    Result<Ok> eraseAsset(const std::filesystem::path& file);
    // A key the file lacks, or holds a refused value for, has its default. So does every key when the file is absent or can't
    // be used.
    Json settings(std::string_view topic, const Migrations& migrations) const;
    // Removes the temporary files that killed writes left. Only orrery-hub calls this, once it holds the workspace. Anything
    // else can open a project while a hub is saving, and would delete the file that was about to be swapped in.
    void sweep();

    // What validate and migrate go through every file with. Paths are from the root.

    // One of the files that isn't an object's, with the kind its migrations go under.
    struct Document {
        std::filesystem::path file;
        std::string kind;
        Id scene; // the folder's, for a scene.json
    };
    struct Contents {
        // project.json, the settings, the prefabs, the models' small files by file, then a scene.json for every folder named by a
        // scene ID, whether it's there or not.
        std::vector<Document> documents;
        // Folders that couldn't be listed, and ones with a scene.json that aren't named by a scene ID. Each path is the folder.
        std::vector<Error> faults;
        // Every link among the project's files, by path, which is the link.
        std::vector<Error> links;
    };
    Contents contents() const;
    // The object files of a scene. None when there's no folder for them, as Git drops empty ones.
    Result<Objects> objects(Id scene) const;
    // The text of one of those files. Its folders and itself were asked about links as they were
    // listed, so they aren't again, which a big scene would feel.
    Result<std::string> object(const std::filesystem::path& file) const;
    static std::filesystem::path sceneFile(Id scene);                  // from the root
    static std::filesystem::path prefabFile(Id prefab);                // from the root
    Result<std::string> text(const std::filesystem::path& file) const; // notFound when it isn't there
    // Writes over a file the way save does.
    Result<Ok> rewrite(const std::filesystem::path& file, const std::string& text);
    // What a topic's settings are when the file says nothing. Empty for a topic the engine doesn't know.
    static Json defaults(std::string_view topic, const Migrations& migrations);

private:
    explicit Project(std::filesystem::path root) : base(std::move(root)) {}

    std::filesystem::path base;
};

// A fault in one of a project's files as an Error about the project has it: the file, from the root, in path, and where in
// the file it went wrong at the front of detail.
Error within(Error fault, const std::filesystem::path& file);

} // namespace orrery
