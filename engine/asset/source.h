// Reading a model's own file, and the files it names, into memory. Nothing outside the model's
// folder is opened.
#pragma once

#include "core/error.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// The most bytes a model's file and everything it names can come to, 1 GiB.
constexpr uint64_t sourceLimit = 1ull << 30;

// Files' bytes, one after another.
using Bytes = std::vector<std::byte>;

// The names a model writes for the files it has apart from it.
using Names = std::span<const std::string>;

// Where each named file lies in the list gather added it to.
using Spans = std::vector<std::span<const std::byte>>;


// Whether a name, with its percents undone, can only lead to something in the model's folder or
// below it. It looks at the text alone and touches no disk.
bool inside(std::string_view name);

// The bytes of the model's own file. notFound when it isn't there, busy when it can't be read,
// range when it's over the limit, and invalid for a link or anything but an ordinary file.
Result<Bytes> read(const std::filesystem::path& file);

// Adds to the model's bytes every file it names, as written in it and in that order, and then each
// file's length as eight bytes, the model's first. Gives back where each named file lies. A refusal
// has the name in detail: what read refuses with, or invalid for a name that could lead out of the
// folder. range is looked at for all of them together before any is read.
Result<Spans> gather(const std::filesystem::path& folder, Names names, Bytes& bytes);

} // namespace orrery
