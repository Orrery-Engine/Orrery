// Reading a scene's object files, looking again for one that a save may have hidden for a moment.
#pragma once

#include "core/error.h"
#include "project/project.h"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace orrery {

// One file, from the root, and what reading it gave.
struct Text {
    std::filesystem::path file;
    Result<std::string> text = Error{};
};


// A scene's object files by name, each with what was read, and a refusal for each link among them.
struct Texts {
    std::vector<Text> files;
    std::vector<Error> links;
};


// Lists and reads a scene's object files. list gives them by name, and read is called from several
// threads. Windows can make a file look missing while a save swaps it, so the folder is listed twice
// and a file that reads as notFound is tried again. That makes losing one rare and doesn't rule it
// out: one still missing comes back as notFound. A failure is the first listing's.
Result<Texts> reread(const std::function<Result<Objects>()>& list,
                     const std::function<Result<std::string>(const std::filesystem::path&)>& read);

} // namespace orrery
