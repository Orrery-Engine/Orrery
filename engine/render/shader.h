// Compiles the shaders in a folder from Slang, once for the whole machine, and keeps them in the
// cache.
#pragma once

#include "asset/cache.h"
#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Slang's types stay out of this header.
namespace slang {
struct IGlobalSession;
}

namespace orrery::render {

// What a compile read: each file's name from the shaders folder, with its bytes, or nothing where
// there was no file to read.
using Files = std::map<std::string, std::optional<std::string>>;


// A file, and the entry point in it that find was asked for.
using Asked = std::pair<std::string, std::string>;


// Whether a name, going from the shaders folder, ends up inside it. The name is judged as text, as
// Windows would read it, so it can be refused without being opened.
bool inside(std::string_view name);


// One thread at a time uses it, as Slang's session isn't thread safe.
class Shaders {
public:
    Shaders(std::filesystem::path folder, Cache& cache);

    // The DXIL for an entry point of a file, compiled only when the cache has none. notFound when
    // the file isn't there. invalid when it doesn't compile or has no such entry point, with the
    // compiler's words in detail, and when it includes a file from outside the folder.
    Result<std::vector<uint8_t>> find(std::string_view file, std::string_view entry);

    // The files find was asked for that would now compile from something else than when they were
    // last tried. A changed include counts against every shader that includes it, and is not named
    // itself.
    std::vector<std::string> stale() const;

private:
    std::filesystem::path folder;
    Cache& cache;

    // Made at the first compile and kept, as it's slow to make.
    std::shared_ptr<slang::IGlobalSession> global;

    // What was last read for each file and entry point. Each has its own, as somebody may save
    // between the two entry points of one file.
    std::map<Asked, Files> tried;
};

} // namespace orrery::render
