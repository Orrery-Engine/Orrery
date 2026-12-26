// orrery, the command line. With a hub running it sends the command there. With none it opens the project itself, holding
// the claim when the command writes. Results go to stdout and errors to stderr, both as JSON, and it exits with 0 or 1.
// capture also exits with 2, when there's no graphics card to take the picture on.

#include "bench/bench.h"
#include "capture.h"
#include "command/command.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/hub.h"
#include "hub/workspace.h"
#include "link/ask.h"
#include "project/project.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

using namespace orrery;

namespace disk = std::filesystem;

// In s, how long to wait on a claim with no hub to ask. The holder is another write, or a hub that's still loading.
constexpr double patience = 10.0;

static const char* const usage =
    "orrery <method> [key=value ...] [--maker <name>]\n"
    "orrery new <folder> name=<name>\n"
    "orrery validate\n"
    "orrery migrate\n"
    "orrery describe [method=<method> | component=<name>]\n"
    "orrery bench [<name> | all]\n"
    "orrery capture scene=<name or ID> camera=<name or ID> size=<width>x<height> out=<file.png> [tick=<n>]\n"
    "\n"
    "describe lists the methods. A command needs a maker, from --maker or else ORRERY_MAKER, and runs on the project\n"
    "in this folder or one above it. A value that reads as JSON is sent as JSON, so name=123 is a number. To send it\n"
    "as text, type name='\"123\"' in PowerShell 7 and name='\\\"123\\\"' in Windows PowerShell.\n";

// What somebody typed.
struct Typed {
    std::string method, word, maker; // word is new's folder or bench's name
    Json params = Json::Map();
    std::map<std::string, std::string> words; // each param's value as it was typed, for capture
};

static Result<Typed> split(int argc, char** argv) {
    Typed typed;
    bool named = false; // whether --maker was given, which then wins even when it's empty
    for (int each = 1; each < argc; each++) {
        const std::string argument = argv[each];
        const auto equals = argument.find('=');

        if (argument == "--maker") {
            if (named || each + 1 == argc || std::string_view(argv[each + 1]).starts_with("--"))
                return Error{"invalid", "--maker", "Give --maker once, with a name after it.", "--maker <name>", ""};
            typed.maker = argv[++each];
            named = true;
        } else if (argument.starts_with("--")) {
            return Error{"unknown", argument, "There's no flag by that name. There's --maker <name>, and --help on its own.", "", ""};
        } else if (typed.method.empty()) {
            typed.method = argument;
        } else if (equals == std::string::npos) {
            const bool takesWord = typed.method == "new" || typed.method == "bench";
            if (!takesWord || !typed.word.empty())
                return Error{"invalid", argument, "A param is written key=value.", "key=value", argument};
            typed.word = argument;
        } else {
            const auto key = argument.substr(0, equals), value = argument.substr(equals + 1);
            if (key.empty() || typed.params.has(key))
                return Error{"invalid", key.empty() ? argument : key, "Each param has a name and is given once.", "", argument};
            if (key == "maker") return Error{"invalid", key, "Give the maker with --maker <name> or in ORRERY_MAKER.", "", ""};
            typed.words[key] = value;
            auto json = parse(value);
            typed.params[key] = json.ok() ? std::move(json.value()) : Json(value);
        }
    }

    if (!named) {
#pragma warning(suppress : 4996) // getenv is unsafe only beside something that changes the environment, and nothing here does
        if (auto set = std::getenv("ORRERY_MAKER")) typed.maker = set;
    }
    return typed;
}

// For new, bench, validate and migrate, which have no method to check their params against.
static Result<Ok> only(const Json& params, std::string_view wanted) {
    for (const auto& [name, value] : params.asMap())
        if (name != wanted) return Error{"unknown", name, "That command has no param by that name. Take it out.", "", ""};
    return Ok{};
}

// The nearest folder, from this one up, with a project.json.
static Result<disk::path> locate() {
    std::error_code failed;
    for (auto folder = disk::current_path();; folder = folder.parent_path()) {
        if (disk::is_regular_file(folder / "project.json", failed)) return folder;
        if (folder == folder.parent_path()) break;
    }
    return Error{"notFound", "project.json",
                 "There's no project in this folder or above it. Change to a project's folder, or make one with orrery new.", "", ""};
}

static Result<Json> create(const Typed& typed, const Migrations& migrations) {
    auto known = only(typed.params, "name");
    if (!known.ok()) return known.error();
    if (typed.word.empty()) return Error{"invalid", "folder", "Say where to make it: orrery new <folder> name=<name>.", "", ""};
    if (!typed.params.has("name")) return Error{"invalid", "name", "Give the project a name with name=<name>.", "text", ""};
    const auto& name = typed.params["name"];
    if (!name.isText()) return Error{"mismatch", "name", "That isn't the kind of value that goes here.", "text", ""};

    auto made = Project::create(typed.word, name.asText(), migrations);
    if (!made.ok()) return made.error();
    return Json(Json::Map{{"folder", platform::spell(disk::absolute(made.value().root()))}});
}

// Under the claim, as it rewrites files that a hub or another write could be saving.
static Result<Json> upgrade(const disk::path& workspace, const Schema& schema, const Migrations& migrations) {
    const auto deadline = platform::now() + patience;
    auto lock = claim(workspace);
    while (!lock.ok()) {
        if (lock.error().code != "busy") return lock.error();
        auto there = Address::read(workspace);
        if ((there.ok() && platform::alive(there.value().pid)) || platform::now() > deadline)
            return Error{"busy", "hub", "A hub or a write has the project. Stop the hub or let the write end, then run migrate again.", "",
                         ""};
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        lock = claim(workspace);
    }

    auto project = Project::open(workspace);
    if (!project.ok()) return project.error();
    auto rewritten = migrate(project.value(), schema, migrations);
    if (!rewritten.ok()) return rewritten.error();
    return Json(Json::Map{{"rewritten", rewritten.value()}});
}

// Runs a hub's method, in the hub that's running or in one of our own.
static Result<Json> send(const disk::path& workspace, const Command& command, const Schema& schema, const Migrations& migrations) {
    const bool writing = Hub::writes(Commands(schema, migrations), command.method);
    // These are about what one hub has seen since it started, and a hub of our own has seen nothing.
    const bool needsHub = command.method == "undo" || command.method == "redo" || command.method == "history" ||
                          command.method == "changes" || command.method == "notices" || command.method == "presence.join" ||
                          command.method == "presence.tell" || command.method == "presence.say" || command.method == "presence.list";

    const auto deadline = platform::now() + patience;
    for (;;) {
        // Read again each time round, as a hub may have started since.
        auto there = Address::read(workspace);
        if (there.ok() && platform::alive(there.value().pid)) {
            auto answer = ask(there.value().port, there.value().token, command);
            if (answer.ok()) return answer;
            // After these two the command hasn't gone in. Any other error is the hub's answer, or leaves it unknown whether
            // it went in, and sending or running it again could do it twice.
            const auto& error = answer.error();
            const bool unsent = (error.code == "notFound" && error.path == "hub") || (error.code == "stale" && error.path == "token");
            if (!unsent) return answer;
        }
        if (needsHub) return Error{"busy", "hub", "needs a running hub", "", ""};

        platform::Lock lock; // declared before the hub, so that it's let go of after it
        if (writing) {
            auto claimed = claim(workspace);
            if (!claimed.ok()) {
                if (claimed.error().code != "busy") return claimed.error();
                if (platform::now() > deadline)
                    return Error{"busy", ".orrery/lock",
                                 "Another write or a starting hub has had the project too long. Nothing changed, so run it again.", "", ""};
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }
            lock = std::move(claimed.value());
            // A hub.json found under the claim is a dead hub's. One that won't go only costs the next command a try at it.
            Address::remove(workspace);
        }

        auto hub = Hub::open(workspace, schema, migrations);
        if (!hub.ok()) return hub.error();
        return hub.value()->run(command);
    }
}

static int refuse(const Error& error) {
    const Json said =
        Json::Map{{"code", error.code}, {"path", error.path}, {"detail", error.detail}, {"want", error.want}, {"got", error.got}};
    std::fputs(write(said).c_str(), stderr);
    return 1;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fputs(usage, stderr);
        return 1;
    }
    if (argc == 2 && (std::string_view(argv[1]) == "help" || std::string_view(argv[1]) == "--help")) {
        std::fputs(usage, stdout);
        return 0;
    }
    auto read = split(argc, argv);
    if (!read.ok()) return refuse(read.error());
    const auto& typed = read.value();

    Schema schema;
    builtin(schema);
    Migrations migrations;

    // These three need no project.
    if (typed.method == "bench") {
        auto known = only(typed.params, "");
        if (!known.ok()) return refuse(known.error());
        return bench::run(typed.word, refuse);
    }
    if (typed.method == "new" || typed.method == "describe") {
        auto answer = typed.method == "new" ? create(typed, migrations) : Hub::describe(Commands(schema, migrations), typed.params);
        if (!answer.ok()) return refuse(answer.error());
        std::fputs(write(answer.value()).c_str(), stdout);
        return 0;
    }

    const bool validating = typed.method == "validate", migrating = typed.method == "migrate";
    if (validating || migrating) {
        auto known = only(typed.params, "");
        if (!known.ok()) return refuse(known.error());
    } else if (typed.maker.empty()) {
        return refuse({"invalid", "maker", "Every command says who sent it. Add --maker <name>, or set ORRERY_MAKER.", "", ""});
    }

    // A hub counts from 0 again each time it starts, and only its name says which one counted a seq.
    // We read the token afresh on every call, so nothing else would show that the hub has changed.
    const auto& since = typed.params["since"];
    if (typed.method == "changes" && since.isInt() && since.asInt() > 0 && !typed.params.has("hub")) {
        return refuse({"invalid", "hub",
                       "A since above 0 needs hub, from the same answer as the seq. If you don't have it from there, read the "
                       "project again and go on from the seq and hub it gives.",
                       "", ""});
    }

    auto workspace = locate();
    if (!workspace.ok()) return refuse(workspace.error());

    if (typed.method == "capture") {
        return capture::run(workspace.value(), typed.words, typed.maker, refuse);
    }

    if (validating) {
        auto project = Project::open(workspace.value());
        if (!project.ok()) return refuse(project.error());
        const auto problems = validate(project.value(), schema, migrations);
        if (problems.empty()) {
            std::puts("no problems");
            return 0;
        }
        std::fputs(write(Json::Map{{"problems", listed(problems)}}).c_str(), stdout);
        return 1;
    }

    auto answer = migrating ? upgrade(workspace.value(), schema, migrations)
                            : send(workspace.value(), {typed.method, typed.params, typed.maker}, schema, migrations);
    if (!answer.ok()) return refuse(answer.error());
    std::fputs(write(answer.value()).c_str(), stdout);
    return 0;
}
