// Links and junctions, through which a path leads somewhere else than it says.
#include "project/links.h"

#include "core/platform.h"

#include <string>
#include <system_error>

namespace orrery {

namespace disk = std::filesystem;


// Whether this type is a link or a junction. A junction is Microsoft's own kind of file type.
static bool isLink(disk::file_type type) { return type == disk::file_type::symlink || type == disk::file_type::junction; }


bool isLink(const disk::path& path) {
    std::error_code failed;
    return isLink(disk::symlink_status(path, failed).type());
}


bool isLink(const disk::directory_entry& entry) {
    std::error_code failed;
    return isLink(entry.symlink_status(failed).type());
}


Error linked(const disk::path& link) {
    auto spelled = platform::spell(link.generic_wstring());
    auto detail = spelled + " is a link to somewhere else, so it isn't part of the project. "
                            "Put a real file or folder there.";

    return {"invalid", spelled, detail, "", ""};
}


Result<Ok> unlinked(const disk::path& root, const disk::path& path) {
    disk::path reached;
    for (const auto& part : path) {
        reached = reached.empty() ? part : disk::path(reached.native() + L'/' + part.native());
        if (isLink(root / reached)) {
            return linked(reached);
        }
    }

    return Ok{};
}

} // namespace orrery
