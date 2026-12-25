#include "project/project.h"

#include "core/jobs.h"
#include "core/platform.h"
#include "project/links.h"
#include "project/settings.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <fstream>
#include <functional>
#include <optional>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>

namespace orrery {

namespace disk = std::filesystem;

// How long something busy is tried again for, in seconds. Windows sleeps about 15 ms at the least, so this is three or four tries.
// With one thread saving while another read the scene nonstop, none needed more than three. A hub saves under its lock.
constexpr double patience = 0.05;

// The version of the small file beside a model. addAsset isn't given the migrations, so it's named here.
constexpr int assetVersion = 1;

// The files at the top of a project, from its root.
static const disk::path projectFile = "project.json", attributesFile = ".gitattributes", ignoreFile = ".gitignore";

static disk::path settingsFile(std::string_view topic) { return disk::path("settings") / (std::string(topic) + ".json"); }

static disk::path sceneFolder(Id scene) { return disk::path("scenes") / scene.text(); }

disk::path Project::sceneFile(Id scene) { return sceneFolder(scene) / "scene.json"; }

static disk::path objectFolder(Id scene) { return sceneFolder(scene) / "objects"; }

static disk::path objectFile(Id scene, Id object) { return objectFolder(scene) / (object.text() + ".json"); }

disk::path Project::prefabFile(Id prefab) { return disk::path("prefabs") / (prefab.text() + ".json"); }

// The small file that holds a model's ID, beside its source.
static disk::path assetFile(const disk::path& model) {
    auto file = model;
    file += ".json";
    return file;
}

static std::string spelled(const disk::path& path) { return platform::spell(path.generic_wstring()); }

static Error refusal(const char* code, const disk::path& path, const char* detail) { return {code, spelled(path), detail, "", ""}; }

// The ID a file or folder is named by, or an empty one when the name isn't an ID of that kind.
static Id named(const disk::path& name, Id::Kind kind) {
    auto id = Id::parse(spelled(name));
    return id.ok() && id.value().kind() == kind ? id.value() : Id{};
}


// Visits what's in a folder, links among it. A folder that isn't there has nothing in it.
static Result<Ok> list(const disk::path& root, const disk::path& folder, const std::function<void(const disk::directory_entry&)>& visit) {
    auto inside = unlinked(root, folder);
    if (!inside.ok()) {
        return inside.error();
    }

    std::error_code failed;
    for (disk::directory_iterator entry(root / folder, failed), end; !failed && entry != end; entry.increment(failed)) visit(*entry);
    if (failed && failed != std::errc::no_such_file_or_directory)
        return refusal("busy", folder, "The folder couldn't be listed. Check that you're allowed to open it.");
    return Ok{};
}

// What's in a folder, by name. None when the folder isn't there, as Git drops empty ones.
static Result<std::vector<disk::directory_entry>> entries(const disk::path& root, const disk::path& folder) {
    std::vector<disk::directory_entry> found;
    auto listed = list(root, folder, [&](const disk::directory_entry& entry) { found.push_back(entry); });
    if (!listed.ok()) return listed.error();
    std::ranges::sort(found, {}, [](const disk::directory_entry& entry) { return entry.path().filename(); });
    return found;
}

// The files among them that end in .json. A link by such a name is among them, so that whoever reads
// it is refused.
static Result<std::vector<disk::path>> jsonFiles(const disk::path& root, const disk::path& folder) {
    auto found = entries(root, folder);
    if (!found.ok()) return found.error();

    std::vector<disk::path> files;
    for (const auto& entry : found.value()) {
        std::error_code unreadable;
        if (entry.path().extension() == ".json" && (isLink(entry) || entry.is_regular_file(unreadable)))
            files.push_back(folder / entry.path().filename());
    }
    return files;
}

// Everything under models, each path from the root with forward slashes.
struct Walk {
    std::vector<disk::path> files;
    std::vector<Error> faults; // the folders that couldn't be listed
};


// Goes through models and the folders in it. A link or a junction is passed over, as it can lead out
// of the project, or back to a folder above and have us going round. contents reports it.
static Walk walk(const disk::path& root) {
    Walk found;
    if (isLink(root / "models")) {
        return found;
    }

    std::vector<disk::path> folders{"models"};

    while (!folders.empty()) {
        auto folder = std::move(folders.back());
        folders.pop_back();

        auto held = entries(root, folder);
        if (!held.ok()) {
            found.faults.push_back(held.error());
            continue;
        }

        for (const auto& entry : held.value()) {
            // Joined by hand, as / would put a backslash in.
            disk::path path = folder.native() + L'/' + entry.path().filename().native();
            std::error_code unreadable;

            // symlink_status, as is_directory and is_regular_file follow a link.
            auto type = entry.symlink_status(unreadable).type();
            if (type == disk::file_type::directory) {
                folders.push_back(std::move(path));
            } else if (!isLink(entry) && entry.is_regular_file(unreadable)) {
                found.files.push_back(std::move(path));
            }
        }
    }

    return found;
}


bool isModel(const disk::path& file) {
    auto ending = file.extension().native();
    std::ranges::transform(ending, ending.begin(), [](wchar_t letter) { return static_cast<wchar_t>(std::towlower(letter)); });

    return ending == L".glb" || ending == L".gltf";
}


// The files a walk found that are a model's small file, in order of file.
static std::vector<disk::path> smallFiles(std::vector<disk::path> files) {
    std::erase_if(files, [](const disk::path& file) {
        auto model = file;
        model.replace_extension();
        return file.extension() != ".json" || !isModel(model);
    });

    std::ranges::sort(files);
    return files;
}


// Whether a model can be at this path, going by its text alone. It decides which file gets written
// or deleted, so both ask before the disk is touched.
static Result<Ok> checkModel(const disk::path& file) {
    const auto& text = file.native();

    // Windows would read these as another path than the one typed. It stops at a zero, and drops a dot
    // or a space from the end of a folder's name or a file's, which takes in . and .. too. An empty
    // part would give one model two spellings.
    bool misread = text.find_first_of(L"\\:") != text.npos || text.starts_with(L'/') ||
                   std::ranges::any_of(text, [](wchar_t letter) { return letter < 32; }) || text.ends_with(L'.') || text.ends_with(L' ') ||
                   text.find(L"./") != text.npos || text.find(L" /") != text.npos || text.find(L"//") != text.npos || text.ends_with(L'/');
    if (misread) {
        return refusal("invalid", file,
                       "Write the path from the project's folder, like models/box.glb, with forward slashes, "
                       "no colon, no doubled or closing slash and no name ending in a dot or a space.");
    }

    if (!isModel(file)) {
        return refusal("mismatch", file, "A model is a .glb or a .gltf file. Pick one of those.");
    }

    if (!text.starts_with(L"models/")) {
        return refusal("invalid", file, "Models live in the models folder. Move it there and start the path with models/.");
    }

    return Ok{};
}


// Every link and junction among the project's files, as a refusal each, by path. None is gone into.
static std::vector<Error> links(const disk::path& root) {
    std::vector<Error> found;
    std::vector<disk::path> folders;
    auto note = [&](const disk::path& place, bool link, bool folder) {
        if (link)
            found.push_back(linked(place));
        else if (folder)
            folders.push_back(place);
    };

    // Named outright, as no listing of the root is taken.
    std::vector<disk::path> top{projectFile, attributesFile, ignoreFile, "settings", "prefabs", "scenes", "models"};
    for (const auto& file : {projectFile, attributesFile, ignoreFile}) {
        top.push_back(disk::path(file) += ".tmp");
    }
    for (const auto& place : top) {
        std::error_code failed;
        note(place, isLink(root / place), disk::is_directory(root / place, failed));
    }

    while (!folders.empty()) {
        auto folder = std::move(folders.back());
        folders.pop_back();

        // A folder that can't be listed is reported by whoever reads it.
        list(root, folder, [&](const disk::directory_entry& entry) {
            std::error_code failed;
            note(folder / entry.path().filename(), isLink(entry), entry.is_directory(failed));
        });
    }

    std::ranges::sort(found, {}, &Error::path);
    return found;
}


// Whether there's a file by exactly this name. Windows would also open it by other capitals or by its
// short name, and the small file would then not have its model's name.
static bool listed(const disk::path& root, const disk::path& file) {
    bool found = false;
    list(root, file.parent_path(), [&](const disk::directory_entry& entry) {
        std::error_code unreadable;
        if (entry.path().filename().native() == file.filename().native() && entry.is_regular_file(unreadable)) {
            found = true;
        }
    });

    return found;
}


// A scene is there once its scene.json is, which is the last thing written when one is made.
static Result<Ok> present(const disk::path& root, Id scene) {
    auto file = Project::sceneFile(scene);
    auto inside = unlinked(root, file);
    if (!inside.ok()) {
        return inside.error();
    }

    std::error_code failed;
    if (!disk::is_regular_file(root / file, failed))
        return refusal("notFound", file, "There's no scene with that ID. It may have been deleted.");
    return Ok{};
}

// Makes an attempt again while it's refused as busy. The last try begins after patience has run out, so a refusal means
// the file was still held then, however long this thread was put aside.
template <class Attempt> static auto patiently(const Attempt& attempt) {
    auto deadline = platform::now() + patience;
    while (true) {
        // Read before the try. Read after it, a file let go in between would be refused without another look.
        bool late = platform::now() >= deadline;
        auto outcome = attempt();
        if (outcome.ok() || outcome.error().code != "busy" || late) {
            return outcome;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

// The whole of a file, or notFound at once when there isn't one. The path in a refusal is left for the caller, who knows it
// from the root. Links are the caller's to ask about.
static Result<std::string> contentsOf(const disk::path& file) {
    return patiently([&]() -> Result<std::string> {
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        if (in) {
            // One byte more than parse takes is enough for it to refuse, and a huge file stays out of memory.
            std::string text(std::min(static_cast<size_t>(in.tellg()), textLimit + 1), '\0');
            in.seekg(0);
            in.read(text.data(), static_cast<std::streamsize>(text.size()));
            if (in) return text;
        }

        std::error_code failed;
        if (disk::status(file, failed).type() == disk::file_type::not_found)
            return Error{"notFound", "", "There's no file there. It may have been deleted.", "", ""};
        return Error{"busy", "", "The file couldn't be opened. Close whatever else has it open and try again.", "", ""};
    });
}

// The same for a path from the root, refused when there's a link on the way to it or at it. The
// link is then in path.
static Result<std::string> slurp(const disk::path& root, const disk::path& path) {
    auto inside = unlinked(root, path);
    if (!inside.ok()) {
        return inside.error();
    }

    return contentsOf(root / path);
}


// Writes beside the target and swaps it in. Links on the way there are the caller's to ask about.
static Result<Ok> swapIn(const disk::path& root, const disk::path& path, const std::string& text) {
    auto target = root / path, temporary = target;
    temporary += ".tmp";

    // overwrite asks about the temporary file itself. The swap waits for all of it, or a short file
    // would go over the good one. It empties the file before it writes, so trying again is safe.
    auto written = patiently([&] { return platform::overwrite(temporary, text); });
    if (!written.ok()) {
        auto error = written.error();
        error.path = spelled(path);
        error.detail = "This is about the .tmp file beside it, and not the file itself. " + error.detail;
        return error;
    }

    auto swapped = patiently([&] { return platform::replace(temporary, target); });
    if (swapped.ok()) return Ok{};
    auto error = swapped.error();
    error.path = spelled(path);
    return error;
}

// Every file the project writes goes through here or through save, and both ask about links first.
static Result<Ok> store(const disk::path& root, const disk::path& path, const std::string& text) {
    auto inside = unlinked(root, path);
    if (!inside.ok()) return inside.error();

    return swapIn(root, path, text);
}

static Result<Ok> discard(const disk::path& root, const disk::path& path) {
    auto inside = unlinked(root, path);
    if (!inside.ok()) return inside.error();

    return patiently([&]() -> Result<Ok> {
        std::error_code failed;
        disk::remove(root / path, failed);
        if (failed) return refusal("busy", path, "The file couldn't be deleted. Close whatever else has it open and try again.");
        return Ok{};
    });
}

static Result<Ok> createFolders(const disk::path& root, const disk::path& path) {
    std::error_code failed;
    // Asked first, as create_directories takes about 3 ms to find there's nothing to make, and a save
    // is timed. The disk is asked each time, since the folder can be deleted under us.
    if (disk::is_directory(root / path, failed)) return Ok{};

    disk::create_directories(root / path, failed);
    if (failed) return refusal("invalid", path, "The folder couldn't be made. Check that no file has its name and you can write there.");
    return Ok{};
}

static Result<Ok> makeFolder(const disk::path& root, const disk::path& path) {
    auto inside = unlinked(root, path);
    if (!inside.ok()) return inside.error();

    return createFolders(root, path);
}

// A file can't give back a name that isn't UTF-8.
static Result<Ok> checkName(const std::string& name) {
    if (parse(write(name)).ok()) return Ok{};
    return Error{"invalid", "name", "A name has to be valid UTF-8.", "", ""};
}

Result<Project> Project::create(const disk::path& root, std::string name, const Migrations& migrations) {
    auto valid = checkName(name);
    if (!valid.ok()) return valid.error();

    // project.json comes last, so a folder left by a killed program isn't taken for a project.
    const std::pair<disk::path, std::string> starting[] = {
        {attributesFile, "*.json text eol=lf\n*.glb binary\n*.png binary\n*.jpg binary\n*.gltf text eol=lf\n"},
        {ignoreFile, ".orrery/\n"},
        {settingsFile("simulation"), write(defaults("simulation", migrations))},
        {projectFile, write(Json::Map{{"name", std::move(name)}, {"v", migrations.latest("project")}})},
    };
    // Every link is found before the first file is written, so that a refusal leaves nothing half made.
    for (const auto& [path, text] : starting) {
        auto inside = unlinked(root, path);
        if (!inside.ok()) return inside.error();
        if (isLink(root / (disk::path(path) += ".tmp")))
            return refusal("invalid", path, "The .tmp file beside it is a link to somewhere else. Delete the .tmp file.");

        std::error_code failed;
        if (disk::exists(root / path, failed))
            return refusal("taken", path, "That file is already there. Pick an empty folder, or move the file out of it.");
    }

    auto made = makeFolder(root, "settings");
    if (!made.ok()) return made.error();
    for (const auto& [path, text] : starting) {
        auto stored = store(root, path, text);
        if (!stored.ok()) return stored.error();
    }
    return Project(root);
}

Result<Project> Project::open(const disk::path& root) {
    auto inside = unlinked(root, projectFile);
    if (!inside.ok()) return inside.error();

    std::error_code failed;
    if (!disk::is_regular_file(root / projectFile, failed))
        return refusal("notFound", projectFile, "There's no project in that folder. Point at the folder that holds project.json.");
    return Project(root);
}

std::vector<Scene> Project::scenes(const Migrations& migrations) const {
    std::vector<Scene> found;
    list(base, "scenes", [&](const disk::directory_entry& entry) {
        auto id = named(entry.path().filename(), Id::Kind::scene);
        if (!id || !present(base, id).ok()) return;

        // Listed even when its file is broken, or its objects would drop out of sight.
        Scene scene{id, ""};
        if (auto text = slurp(base, sceneFile(id)); text.ok()) {
            auto file = parse(text.value());
            if (file.ok() && migrations.lift("scene", file.value()).ok()) scene.name = file.value()["name"].asText();
        }
        found.push_back(std::move(scene));
    });
    std::ranges::sort(found, {}, &Scene::id);
    return found;
}

Result<Id> Project::addScene(std::string name, const Migrations& migrations) {
    auto valid = checkName(name);
    if (!valid.ok()) return valid.error();

    auto random = Random::fresh();
    auto id = Id::make(Id::Kind::scene, random);
    auto made = makeFolder(base, sceneFolder(id));
    if (!made.ok()) return made.error();
    Json file = Json::Map{{"id", id.text()}, {"name", std::move(name)}, {"v", migrations.latest("scene")}};
    auto stored = store(base, sceneFile(id), write(file));
    if (!stored.ok()) return stored.error();
    return id;
}

Result<std::vector<Record>> Project::read(Id scene, const Schema& schema, const Migrations& migrations) const {
    if (auto there = present(base, scene); !there.ok()) return there.error();

    // By name, so that with several bad files the same one is reported whichever thread gets to it first.
    auto listed = objects(scene);
    if (!listed.ok()) return listed.error();
    const auto& [files, links] = listed.value();
    if (!links.empty()) return links.front();

    std::vector<std::optional<Result<Record>>> loaded(files.size());
    each(files.size(), [&](size_t index) {
        auto text = contentsOf(base / files[index]);
        if (text.ok())
            loaded[index] = readObject(text.value(), schema, migrations);
        else if (text.error().code != "notFound")
            loaded[index] = text.error();
    });

    std::vector<Record> records;
    records.reserve(files.size());
    for (size_t index = 0; index < files.size(); index++) {
        // Erased since the folder was listed.
        if (!loaded[index]) continue;
        auto& outcome = *loaded[index];
        if (!outcome.ok()) return within(outcome.error(), files[index]);
        records.push_back(std::move(outcome.value()));
    }
    // A file's name can differ from the ID inside it.
    std::ranges::stable_sort(records, {}, &Record::id);
    return records;
}

Result<Ok> Project::save(Id scene, const Record& record) {
    // A save is timed against a budget, so links are asked about once: the whole of the object's path,
    // which has the scene's folders on it, and then scene.json.
    auto path = objectFile(scene, record.id);
    if (auto inside = unlinked(base, path); !inside.ok()) return inside.error();

    auto file = sceneFile(scene);
    if (isLink(base / file)) return linked(file);
    std::error_code failed;
    if (!disk::is_regular_file(base / file, failed))
        return refusal("notFound", file, "There's no scene with that ID. It may have been deleted.");

    auto made = createFolders(base, objectFolder(scene));
    if (!made.ok()) return made.error();
    return swapIn(base, path, writeObject(record));
}

Result<Ok> Project::erase(Id scene, Id object) { return discard(base, objectFile(scene, object)); }

disk::path Project::file(Id scene, Id object) const { return base / objectFile(scene, object); }

std::vector<Id> Project::prefabs() const {
    std::vector<Id> found;
    // A folder that can't be listed is reported through contents.
    if (auto files = jsonFiles(base, "prefabs"); files.ok())
        for (const auto& file : files.value())
            if (auto id = named(file.stem(), Id::Kind::prefab); id && !isLink(base / file)) found.push_back(id);
    std::ranges::sort(found);
    return found;
}

Result<Prefab> Project::prefab(Id id, const Schema& schema, const Migrations& migrations) const {
    const auto file = prefabFile(id);
    auto held = text(file);
    if (!held.ok()) {
        auto error = held.error();
        if (error.path.empty()) error.path = spelled(file);
        return error;
    }
    auto read = readPrefab(held.value(), schema, migrations);
    if (!read.ok()) return within(read.error(), file);
    if (read.value().id != id)
        return within({"invalid", "id", "The file's name and the ID inside it differ. Make them match.", "", ""}, file);
    return read;
}

Result<Ok> Project::savePrefab(const Prefab& prefab) {
    auto made = makeFolder(base, "prefabs");
    if (!made.ok()) return made.error();
    return store(base, prefabFile(prefab.id), writePrefab(prefab));
}

Result<Ok> Project::erasePrefab(Id id) { return discard(base, prefabFile(id)); }


// Every model that has an ID, by ID and then by file.
std::vector<Asset> Project::assets(const Migrations& migrations) const {
    std::vector<Asset> found;

    for (const auto& file : smallFiles(walk(base).files)) {
        auto text = slurp(base, file);
        if (!text.ok()) {
            continue;
        }

        auto held = parse(text.value());
        if (!held.ok() || !migrations.lift("asset", held.value()).ok()) {
            continue;
        }

        auto id = Id::parse(std::as_const(held.value())["id"].asText());
        if (id.ok() && id.value().kind() == Id::Kind::asset) {
            auto model = file;
            model.replace_extension();
            found.push_back({id.value(), std::move(model)});
        }
    }

    std::ranges::sort(found, {}, [](const Asset& asset) { return std::tie(asset.id, asset.file); });
    return found;
}


// Gives a model its ID, in a new small file beside it.
Result<Ok> Project::addAsset(const Asset& asset) {
    auto allowed = checkModel(asset.file);
    if (!allowed.ok()) {
        return allowed.error();
    }

    auto inside = unlinked(base, asset.file);
    if (!inside.ok()) {
        // Named by the model, as the caller knows it. detail says which part is the link.
        auto error = inside.error();
        error.path = spelled(asset.file);
        return error;
    }

    if (!listed(base, asset.file)) {
        return refusal("notFound", asset.file, "There's no file by that name. Spell it as it is on disk, capitals and all.");
    }

    // Anything but a sure "not there" counts, as we never write over one.
    auto small = assetFile(asset.file);
    std::error_code failed;
    if (disk::symlink_status(base / small, failed).type() != disk::file_type::not_found) {
        return refusal("taken", asset.file, "That model has its .json file already. Erase its ID first if you want a new one.");
    }

    Json file = Json::Map{{"id", asset.id.text()}, {"v", assetVersion}};
    return store(base, small, write(file));
}


// Takes a model's ID away. The source isn't looked for, as it may have gone already.
Result<Ok> Project::eraseAsset(const disk::path& file) {
    auto allowed = checkModel(file);
    if (!allowed.ok()) {
        return allowed.error();
    }

    auto small = assetFile(file);
    auto inside = unlinked(base, small);
    if (!inside.ok()) {
        // The small file being the link is named as it is, and a linked folder by the model.
        auto error = inside.error();
        if (error.path != spelled(small)) {
            error.path = spelled(file);
        }
        return error;
    }

    return discard(base, small);
}


Json Project::defaults(std::string_view topic, const Migrations& migrations) {
    Json standing{Json::Map()};
    for (const auto& field : fields(topic)) standing[field.name] = field.fallback;
    if (!standing.asMap().empty()) standing["v"] = migrations.latest("settings");
    return standing;
}

Json Project::settings(std::string_view topic, const Migrations& migrations) const {
    auto standing = defaults(topic, migrations);
    auto text = slurp(base, settingsFile(topic));
    if (!text.ok()) return standing;
    auto held = parse(text.value());
    if (!held.ok() || !migrations.lift("settings", held.value()).ok()) return standing;

    for (const auto& [key, value] : standing.asMap())
        if (!held.value().has(key)) held.value()[key] = value;
    // validate reports a refused value, and it still mustn't reach the game.
    for (const auto& field : fields(topic))
        if (!check(field, held.value()[field.name]).ok()) held.value()[field.name] = field.fallback;
    return held.value();
}

Project::Contents Project::contents() const {
    Contents found;
    found.documents.push_back({projectFile, "project", {}});
    found.links = links(base);

    // A linked folder is among the links, so only other faults are added.
    auto unread = [&](const Error& fault) {
        if (fault.code != "invalid") found.faults.push_back(fault);
    };

    auto settings = jsonFiles(base, "settings");
    if (!settings.ok())
        unread(settings.error());
    else
        for (const auto& file : settings.value()) found.documents.push_back({file, "settings", {}});

    auto prefabs = jsonFiles(base, "prefabs");
    if (!prefabs.ok())
        unread(prefabs.error());
    else
        for (const auto& file : prefabs.value()) found.documents.push_back({file, "prefab", {}});

    auto models = walk(base);
    found.faults.insert(found.faults.end(), models.faults.begin(), models.faults.end());
    for (const auto& file : smallFiles(std::move(models.files))) {
        found.documents.push_back({file, "asset", {}});
    }

    auto scenes = entries(base, "scenes");
    if (!scenes.ok()) {
        unread(scenes.error());
        return found;
    }
    for (const auto& entry : scenes.value()) {
        std::error_code failed;
        if (isLink(entry) || !entry.is_directory(failed)) continue;
        if (auto scene = named(entry.path().filename(), Id::Kind::scene)) {
            found.documents.push_back({sceneFile(scene), "scene", scene});
        } else {
            auto folder = disk::path("scenes") / entry.path().filename();
            auto kind = disk::status(entry.path() / "scene.json", failed).type();
            // Nothing reads such a folder, so what's in it would be out of sight.
            if (kind == disk::file_type::regular)
                found.faults.push_back(
                    refusal("invalid", folder, "The folder has a scene.json and isn't named by a scene ID. Rename it to the scene's ID."));
            else if (kind == disk::file_type::none)
                found.faults.push_back(
                    refusal("busy", folder, "The folder couldn't be looked into. Check that you're allowed to open it."));
        }
    }
    return found;
}

Result<Objects> Project::objects(Id scene) const {
    auto folder = objectFolder(scene);
    auto held = entries(base, folder);
    if (!held.ok()) return held.error();

    Objects found;
    for (const auto& entry : held.value()) {
        if (entry.path().extension() != ".json") continue;
        auto file = folder / entry.path().filename();
        std::error_code unreadable;
        if (isLink(entry))
            found.links.push_back(linked(file));
        else if (entry.is_regular_file(unreadable))
            found.files.push_back(std::move(file));
    }
    return found;
}

Result<std::string> Project::object(const disk::path& file) const { return contentsOf(base / file); }

Result<std::string> Project::text(const disk::path& file) const { return slurp(base, file); }

Result<Ok> Project::rewrite(const disk::path& file, const std::string& text) { return store(base, file, text); }

Error within(Error fault, const disk::path& file) {
    if (!fault.path.empty()) fault.detail = fault.path + ": " + fault.detail;
    fault.path = spelled(file);
    return fault;
}

void Project::sweep() {
    // Only what store could have left, so that somebody's own notes.tmp stays. A file that won't go is written over by the
    // next save of its target.
    auto clear = [&](const disk::path& target) {
        // A link at the .tmp itself is deleted, which takes only the link. Nothing is deleted through a folder that's one.
        if (!unlinked(base, target.parent_path()).ok()) return;
        auto temporary = base / target;
        temporary += ".tmp";
        std::error_code failed;
        if (disk::is_regular_file(temporary, failed)) disk::remove(temporary, failed);
    };

    for (const auto& target : {projectFile, attributesFile, ignoreFile, settingsFile("simulation")}) clear(target);
    list(base, "prefabs", [&](const disk::directory_entry& left) {
        auto name = left.path().filename();
        if (name.extension() != ".tmp" || name.stem().extension() != ".json") return;
        if (auto prefab = named(name.stem().stem(), Id::Kind::prefab)) clear(prefabFile(prefab));
    });
    for (const auto& left : walk(base).files) {
        auto target = left;
        target.replace_extension();
        auto model = target;
        model.replace_extension();

        if (left.extension() == ".tmp" && target.extension() == ".json" && isModel(model)) {
            clear(target);
        }
    }

    // Every folder named as a scene, as one that was killed before its scene.json was swapped in isn't a scene yet.
    list(base, "scenes", [&](const disk::directory_entry& entry) {
        auto scene = named(entry.path().filename(), Id::Kind::scene);
        if (!scene) return;
        clear(sceneFile(scene));

        list(base, objectFolder(scene), [&](const disk::directory_entry& left) {
            auto name = left.path().filename();
            if (name.extension() != ".tmp" || name.stem().extension() != ".json") return;
            if (auto object = named(name.stem().stem(), Id::Kind::object)) clear(objectFile(scene, object));
        });
    });
}

} // namespace orrery
