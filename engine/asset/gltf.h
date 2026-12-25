// Reading a glTF model's triangles into the form the engine bakes.
#pragma once

#include "asset/model.h"
#include "core/error.h"

#include <filesystem>

namespace orrery {

// The model in a .glb, or in a .gltf with its data written inside it. A file that names another is
// invalid, and nothing is opened for it. path in a refusal is the file's name. notFound when the
// file isn't there, busy when it can't be read, range when it or the model it would bake into is
// over the limit, and invalid for anything else wrong with it.
Result<Model> import(const std::filesystem::path& file);

} // namespace orrery
