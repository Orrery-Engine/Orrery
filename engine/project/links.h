// Links and junctions, through which a path leads somewhere else than it says.
#pragma once

#include "core/error.h"

#include <filesystem>

namespace orrery {

// Whether there's a link or a junction at a path.
bool isLink(const std::filesystem::path& path);

// Whether a listed entry is one. The listing has its type already, so the disk isn't asked again.
bool isLink(const std::filesystem::directory_entry& entry);

// The refusal for a link: invalid, with the link in path.
Error linked(const std::filesystem::path& link);

// Refuses a path from the root with a link or a junction anywhere along it, itself included, as what's
// read, written or deleted there would be outside the root. The root isn't looked at, and a part that
// isn't there is left for the caller.
Result<Ok> unlinked(const std::filesystem::path& root, const std::filesystem::path& path);

} // namespace orrery
