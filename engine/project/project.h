#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"
#include "project/files.h"
#include "project/migrate.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

struct Scene {
    Id id;
    std::string name; // empty when its scene.json can't be read
};

// A project on disk, as a folder of small files. Every file is written beside its target and swapped in, so a program killed
// partway leaves the old file or the new one. The path in an Error is relative to the root, with forward slashes. Opening
// and reading never change the disk.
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
    // A key the file lacks has its default, and so does every key when the file is absent or can't be used.
    Json settings(std::string_view topic, const Migrations& migrations) const;
    // Removes the temporary files that killed writes left. Only the hub calls this, once as it starts. A runner or a check
    // can open a project while the hub is saving, and would delete the file the hub was about to swap in.
    void sweep();

private:
    explicit Project(std::filesystem::path root) : base(std::move(root)) {}

    std::filesystem::path base;
};

} // namespace orrery
