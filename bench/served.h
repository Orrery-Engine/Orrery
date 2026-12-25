// An orrery-hub started for a benchmark.
#pragma once

#include "core/error.h"
#include "core/platform.h"
#include "hub/workspace.h"

#include <filesystem>
#include <memory>

namespace orrery::bench {

// Ends a program and waits for it, so that its folder can be deleted afterwards.
struct End {
    void operator()(platform::Program* program) const;
};

struct Served {
    std::unique_ptr<platform::Program, End> program;
    Address address;
};

// Starts a hub on the project and gives back once it has said where it is.
Result<Served> serve(const std::filesystem::path& project);

} // namespace orrery::bench
