// The hub's side of a run: finding the hub and taking in what it applies.

#pragma once

#include "game.h"

#include "core/error.h"
#include "core/id.h"
#include "hub/workspace.h"
#include "link/link.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace orrery::runner {

// A running hub, and the scene as it gave it.
struct Joined {
    Address address;
    Start start;
    std::vector<Problem> problems; // what the hub lists for this scene's objects
};


// Finds the workspace's hub and reads the scene from it. Gives back all three, or why it couldn't.
Result<Joined> find(const std::filesystem::path& workspace, const std::string& maker, const std::string& scene);


// Gives back why a run can't go on from what its link gave, if it can't: the link is lost, or a change
// needs the scene read again.
std::optional<Error> ended(const Result<std::vector<Change>>& taken, Id scene);


// Puts what a hub applied into the run, and into the recording under the same tick. Gives back the
// seqs of the edits it put in.
std::vector<uint64_t> feed(Game& game, std::vector<Change> changes);

} // namespace orrery::runner
