// Reading a glTF model's triangles into the form the engine bakes.
#pragma once

#include "asset/model.h"
#include "core/error.h"

#include <filesystem>
#include <memory>
#include <stop_token>
#include <string>

namespace orrery {

// A model's file and every file it names, read and checked but not baked, so that its key is known
// before the slow part.
class Gltf {
public:
    // Reads a .glb or a .gltf, and the files it names in its folder or below. path in a refusal
    // is the model file's name. notFound when the file or one it names isn't there, busy when one
    // can't be read, range when together they're over the limit, and invalid for any other fault
    // in them.
    static Result<Gltf> open(const std::filesystem::path& file);

    Gltf(Gltf&&) noexcept;
    Gltf& operator=(Gltf&&) noexcept;
    ~Gltf();

    const std::string& key() const; // the name its bake is kept under

    // The model. busy when it's told to stop, range when it would be over the limit, and invalid
    // for what only baking finds wrong. path in a refusal is the file's name.
    Result<Model> bake(std::stop_token stop = {}) const;

private:
    // Apart, so that whoever includes this doesn't compile fastgltf.
    struct Held;
    explicit Gltf(std::unique_ptr<Held> held);
    std::unique_ptr<Held> held;
};

// Gltf::open and then bake.
Result<Model> import(const std::filesystem::path& file);

} // namespace orrery
