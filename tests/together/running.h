// What the tests that start orrery-run share: a folder to start it on, and a hub serving that folder
// from inside the test. The build puts the programs in build/dev.
#pragma once

#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/server.h"
#include "hub/workspace.h"
#include "link/ask.h"

#include <doctest/doctest.h>
#include <httplib.h>
// A macro of Windows' own, which httplib.h brings in. It would stand in for any name spelled so.
#undef small

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

// In s, how long a runner gets to do the thing a test waits for. A loaded laptop has taken over twenty.
constexpr double hang = 60;

inline const std::string token = "these-words-stand-in-for-a-token";
inline const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();


struct Ran {
    int exit = -1;
    orrery::Json out, err;           // what it printed at the end, null when it printed nothing
    std::vector<orrery::Json> lines; // what it printed on the way, one to a line
    std::string complaint;           // what it printed to stderr, as it was
};


// A folder of this run's own for a project, taken away afterwards. Whoever derives puts the project
// in it.
struct Folder {
    std::filesystem::path folder;

    explicit Folder(const std::string& name)
        : folder(std::filesystem::temp_directory_path() / (name + " " + std::to_string(orrery::platform::pid()))) {
        std::filesystem::remove_all(folder);
    }

    ~Folder() {
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }

    std::string quoted(const std::string& name) const { return "\"" + (folder / name).string() + "\""; }

    Ran run(const std::string& arguments) const {
        const auto program = root / "build" / "dev" / "orrery-run.exe";
        return shell("\"" + program.string() + "\" \"" + folder.string() + "\" " + arguments);
    }

    // Runs a line as cmd reads it. Safe to call on several threads at once.
    Ran shell(const std::string& command) const {
        static std::atomic<int> started = 0;
        const auto errors = folder / ("errors" + std::to_string(started++) + ".txt");
        // cmd takes the outer pair of quotes off and leaves the ones inside.
        const auto line = "\"" + command + " 2>\"" + errors.string() + "\"\"";
        auto pipe = _popen(line.c_str(), "rb");
        std::string said;
        char part[4096];
        for (size_t got = 0; (got = std::fread(part, 1, sizeof part, pipe)) > 0;) {
            said.append(part, got);
        }

        Ran ran;
        ran.exit = _pclose(pipe);

        // A line printed on the way starts with {" and the document at the end never does.
        std::istringstream printed(said);
        std::string rest;
        for (std::string next; std::getline(printed, next);) {
            if (next.starts_with("{\"")) {
                ran.lines.push_back(orrery::parse(next).value());
            } else {
                rest += next + "\n";
            }
        }
        if (auto out = orrery::parse(rest); out.ok()) {
            ran.out = out.value();
        }

        std::ifstream in(errors, std::ios::binary);
        ran.complaint.assign(std::istreambuf_iterator<char>(in), {});
        if (auto err = orrery::parse(ran.complaint); err.ok()) {
            ran.err = err.value();
        }
        return ran;
    }

    void say(int port, const std::string& with) const {
        std::filesystem::create_directories(folder / ".orrery");
        REQUIRE(orrery::Address{orrery::platform::pid(), port, with}.write(folder).ok());
    }
};


// A real hub over the folder, inside this process. It knows the builtin components only, as
// orrery-hub does. Whoever reads hub.json is passed on to it through a door of the test's own, which
// sees when the runner has been given the scene.
struct Serving {
    orrery::Schema schema;
    orrery::Migrations migrations;
    std::unique_ptr<orrery::Hub> hub;
    std::unique_ptr<orrery::Server> server;
    httplib::Server door;
    int port = door.bind_to_any_port("127.0.0.1");
    std::atomic<int> reads = 0; // of the scene, by the runner
    std::thread listener;

    explicit Serving(const Folder& workspace) {
        orrery::builtin(schema);
        hub = std::move(orrery::Hub::open(workspace.folder, schema, migrations).value());
        server = std::make_unique<orrery::Server>(*hub, token);
        const int behind = server->listen().value();

        door.Post("/rpc", [this, behind](const httplib::Request& request, httplib::Response& response) {
            httplib::Client client("127.0.0.1", behind);
            client.set_read_timeout(std::chrono::seconds(40));
            const httplib::Headers headers{{"Authorization", request.get_header_value("Authorization")}};
            auto answer = client.Post("/rpc", headers, request.body, "application/json");
            if (!answer) {
                response.status = httplib::StatusCode::InternalServerError_500;
                return;
            }

            response.status = answer->status;
            response.set_content(answer->body, "application/json");

            const orrery::Json asked = orrery::parse(request.body).value();
            if (asked["method"] == orrery::Json("scene.read") && asked["params"]["maker"] == orrery::Json("remy.run")) {
                reads++;
            }
        });
        listener = std::thread([this] { door.listen_after_bind(); });
        door.wait_until_ready();
        workspace.say(port, token);
    }
    ~Serving() {
        door.stop();
        listener.join();
        server.reset();
    }

    orrery::Json send(const std::string& method, const orrery::Json& params) const {
        return orrery::ask(port, token, {method, params, "kit"}).value();
    }

    // Waits until the runner has been given the scene, or gives up. That it has
    // asked for something isn't enough, as it asks for status first, and an edit made then would
    // already be in the scene it reads.
    void await() const {
        const auto deadline = orrery::platform::now() + hang;
        while (reads == 0 && orrery::platform::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        REQUIRE(reads > 0);
    }
};
