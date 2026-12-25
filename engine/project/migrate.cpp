#include "project/migrate.h"

#include "core/jobs.h"
#include "project/files.h"
#include "project/project.h"

#include <exception>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace orrery {

void Migrations::add(std::string kind, int from, std::function<void(Json&)> lift) {
    if (!steps[kind].emplace(from, std::move(lift)).second)
        throw std::logic_error("There is already a step from version " + std::to_string(from) + " of " + kind + " files.");
}

int Migrations::latest(std::string_view kind) const {
    auto found = steps.find(kind);
    return found == steps.end() ? 1 : static_cast<int>(found->second.rbegin()->first + 1);
}

Result<Ok> Migrations::lift(std::string_view kind, Json& file) const {
    if (!file.isMap()) return Error{"mismatch", "", "A file has to hold a map, inside { and }.", "a map", ""};
    if (!file.has("v")) return Error{"invalid", "v", "The file has no v, its version number. Add it.", "", ""};
    // Asked through a const view, which adds nothing to the file.
    const Json& given = std::as_const(file)["v"];
    if (!given.isInt()) return Error{"mismatch", "v", "A version is a whole number.", "an integer with no decimal point", ""};

    auto version = given.asInt();
    auto newest = latest(kind);
    if (version > newest)
        return Error{"invalid", "v", "A newer Orrery wrote this file. Update Orrery to open it.", "at most " + std::to_string(newest),
                     std::to_string(version)};

    auto found = steps.find(kind);
    while (version < newest) {
        if (found == steps.end() || !found->second.contains(version))
            return Error{"invalid", "v", "Orrery can't bring a file of this version up to date. Check its v.", "", std::to_string(version)};
        try {
            found->second.at(version)(file);
            file["v"] = ++version;
        } catch (const std::exception&) {
            // Usually Json, refusing to write into a value of a kind the step didn't expect.
            return Error{"invalid", "v", "The file couldn't be brought up to date. Something in it isn't what its version should hold.", "",
                         std::to_string(version)};
        }
    }
    return Ok{};
}

// What a file would become, or nothing when it isn't behind.
static Result<std::optional<std::string>> raised(const Project& project, const std::filesystem::path& path, const std::string& kind,
                                                 const Schema& schema, const Migrations& migrations) {
    // Objects are many, and were asked about links as their folder was listed.
    auto text = kind == "object" ? project.object(path) : project.text(path);
    if (!text.ok()) {
        // A scene's folder without its scene.json, or a file erased since it was listed. There's nothing to rewrite.
        if (text.error().code == "notFound") return std::optional<std::string>();
        return text.error();
    }
    auto file = parse(text.value());
    if (!file.ok()) return file.error();
    bool current = std::as_const(file.value())["v"] == Json(migrations.latest(kind));

    // An object is written from its record, so it has to be one that reads.
    if (kind == "object") {
        auto record = readObject(text.value(), schema, migrations);
        if (!record.ok()) return record.error();
        if (current) return std::optional<std::string>();
        return std::optional(writeObject(record.value()));
    }
    // So is a prefab.
    if (kind == "prefab") {
        auto prefab = readPrefab(text.value(), schema, migrations);
        if (!prefab.ok()) return prefab.error();
        if (current) return std::optional<std::string>();
        return std::optional(writePrefab(prefab.value()));
    }
    auto lifted = migrations.lift(kind, file.value());
    if (!lifted.ok()) return lifted.error();
    if (current) return std::optional<std::string>();
    return std::optional(write(file.value()));
}

Result<int> migrate(Project& project, const Schema& schema, const Migrations& migrations) {
    auto contents = project.contents();
    for (const auto& fault : contents.faults)
        // A folder that couldn't be listed may hide files. A wrongly named one is read by nothing, and stays as it is.
        if (fault.code == "busy") return fault;
    // What's behind a link isn't migrated, and an ok would say the whole project was.
    if (!contents.links.empty()) return contents.links.front();

    std::vector<std::pair<std::filesystem::path, std::string>> files; // each with its kind
    for (const auto& document : contents.documents) {
        files.emplace_back(document.file, document.kind);
        if (document.kind != "scene") continue;
        auto objects = project.objects(document.scene);
        if (!objects.ok()) return objects.error();
        const auto& links = objects.value().links;
        if (!links.empty()) return links.front();
        for (auto& file : objects.value().files) files.emplace_back(std::move(file), "object");
    }

    // Every file is read before the first one is written.
    std::vector<std::optional<Result<std::optional<std::string>>>> outcomes(files.size());
    each(files.size(),
         [&](size_t index) { outcomes[index] = raised(project, files[index].first, files[index].second, schema, migrations); });
    for (size_t index = 0; index < files.size(); index++)
        if (!outcomes[index]->ok()) return within(outcomes[index]->error(), files[index].first);

    int rewritten = 0;
    for (size_t index = 0; index < files.size(); index++) {
        const auto& text = outcomes[index]->value();
        if (!text) continue;
        auto stored = project.rewrite(files[index].first, *text);
        if (!stored.ok()) return stored.error();
        rewritten++;
    }
    return rewritten;
}

} // namespace orrery
