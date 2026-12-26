#include "hub/server.h"

#include "core/platform.h"
#include "describe/builtin.h"
#include "link/ask.h"
#include "project/files.h"
#include "project/project.h"

#include <doctest/doctest.h>
#include <httplib.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

using orrery::Hub;
using orrery::Id;
using orrery::Json;
namespace files = std::filesystem;

namespace {

const std::string token = "these-words-stand-in-for-a-token";
const std::string door = "e_ddykaf3a78p6", lamp = "e_kk91haf11gg0";
const std::string listing = R"({"jsonrpc":"2.0","id":1,"method":"scene.list","params":{"maker":"remy"}})";

// The server's own waiterLimit, private to hub/server.cpp: how many calls to changes may wait at once.
constexpr int waiterLimit = 16;

// Seconds for stopping to answer everyone. A call left behind sits out its 30, and a laptop with
// every core busy has taken 1.5.
constexpr double stopLimit = 10;

struct Trap {
    int value = 0;
};

// A project of its own with a hub over it and a server over that. The server goes first, as it has to.
struct Served {
    files::path folder = files::temp_directory_path() / ("orrery server " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;
    const Id scene = Id::parse("s_8xshnvnfwaxp").value();
    std::unique_ptr<Hub> hub;
    std::unique_ptr<orrery::Server> server;
    int port = 0;

    Served() {
        orrery::builtin(schema);
        files::remove_all(folder);
        auto sample = files::path(__FILE__).parent_path().parent_path().parent_path() / "samples" / "minimal";
        files::copy(sample, folder, files::copy_options::recursive);
    }
    ~Served() {
        server.reset();
        hub.reset();
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // Each test calls this once its schema is as it wants it.
    void serve() {
        hub = std::move(Hub::open(folder, schema, migrations).value());
        server = std::make_unique<orrery::Server>(*hub, token);
        port = server->listen().value();
    }

    orrery::Result<Json> send(const std::string& maker, const std::string& method, const std::string& params = "{}") const {
        return orrery::ask(port, token, {method, orrery::parse(params).value(), maker});
    }

    // The hash of the scene as its files hold it.
    uint64_t reloaded() const {
        auto project = orrery::Project::open(folder).value();
        orrery::World world(schema);
        for (const auto& record : orrery::ordered(project.read(scene, schema, migrations).value()))
            REQUIRE(orrery::put(world, record).ok());
        return orrery::hash(world);
    }
};

struct Reply {
    int status = 0; // 0 when nothing came back
    std::string body;
};

// A request as any program on the machine could send it. An empty bearer or origin leaves that header out.
Reply post(int port, const std::string& bearer, const std::string& body, const std::string& origin = "") {
    httplib::Client client("127.0.0.1", port);
    httplib::Headers headers;
    if (!bearer.empty()) headers.emplace("Authorization", "Bearer " + bearer);
    if (!origin.empty()) headers.emplace("Origin", origin);
    auto got = client.Post("/rpc", headers, body, "application/json");
    return got ? Reply{got->status, got->body} : Reply{};
}

int rpcCode(const Reply& reply) { return static_cast<int>(orrery::parse(reply.body).value()["error"]["code"].asInt()); }

std::string setting(const std::string& id, const std::string& path, const std::string& value) {
    return "{\"id\": \"" + id + "\", \"path\": \"" + path + "\", \"value\": " + value + "}";
}

// The machine's own addresses that another machine could reach it on.
std::vector<std::string> lanAddresses() {
    char name[256] = {};
    if (gethostname(name, sizeof name) != 0) return {};
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(name, nullptr, &hints, &found) != 0) return {};
    std::vector<std::string> addresses;
    for (auto each = found; each; each = each->ai_next) {
        char text[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(each->ai_addr)->sin_addr, text, sizeof text);
        std::string address = text;
        if (!address.starts_with("127.") && !address.starts_with("169.254.")) addresses.push_back(address);
    }
    freeaddrinfo(found);
    return addresses;
}

// A connection that's opened and then says nothing.
struct Silent {
    SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    explicit Silent(int port) {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
        REQUIRE(connect(socket, reinterpret_cast<sockaddr*>(&to), sizeof to) == 0);
    }
    Silent(const Silent&) = delete;
    ~Silent() { closesocket(socket); }
};

// Another program that answers on a port, in whatever way a test gives it.
struct Impostor {
    httplib::Server http;
    int port = http.bind_to_any_port("127.0.0.1");
    std::thread listener;
    explicit Impostor(httplib::Server::Handler answer) {
        http.Post("/rpc", std::move(answer));
        listener = std::thread([this] { http.listen_after_bind(); });
        http.wait_until_ready();
    }
    ~Impostor() {
        http.stop();
        listener.join();
    }
};

double since(double start) { return orrery::platform::now() - start; }

} // namespace

TEST_CASE_FIXTURE(Served, "a request without the token is turned away") {
    serve();
    CHECK(post(port, "", listing).status == 401);
}

TEST_CASE_FIXTURE(Served, "a request with the wrong token is turned away") {
    serve();
    CHECK(post(port, "ffffffffffffffffffffffffffffffff", listing).status == 401);
    // One character short, one long, and one wrong at the very end.
    CHECK(post(port, token.substr(0, 31), listing).status == 401);
    CHECK(post(port, token + "0", listing).status == 401);
    CHECK(post(port, token.substr(0, 31) + "0", listing).status == 401);
}

TEST_CASE_FIXTURE(Served, "a request from a web page's origin is turned away") {
    serve();
    CHECK(post(port, token, listing, "https://example.com").status == 403);
    CHECK(post(port, token, listing, "null").status == 403);
    CHECK(post(port, token, listing, "http://127.0.0.1:1").status == 403);
    CHECK(post(port, token, listing, "http://127.0.0.1:" + std::to_string(port)).status == 200);
    CHECK(post(port, token, listing, "http://localhost:" + std::to_string(port)).status == 200);
}

TEST_CASE_FIXTURE(Served, "the server answers only on the loopback address") {
    serve();
    auto addresses = lanAddresses();
    if (addresses.empty()) {
        MESSAGE("skipped: this machine has no address but the loopback one");
        return;
    }
    for (const auto& address : addresses) {
        httplib::Client client(address, port);
        client.set_connection_timeout(std::chrono::seconds(5));
        CHECK_FALSE(client.Post("/rpc", listing, "application/json"));
    }
}

TEST_CASE_FIXTURE(Served, "a stranger is turned away before their body is asked for") {
    serve();
    httplib::Client client("127.0.0.1", port);
    bool sent = false;
    auto got = client.Post(
        "/rpc", httplib::Headers{}, size_t{100'000},
        [&](size_t, size_t length, httplib::DataSink& sink) {
            sent = true;
            std::string filler(length, ' ');
            return sink.write(filler.data(), filler.size());
        },
        "application/json");
    REQUIRE(got);
    CHECK(got->status == 401);
    CHECK_FALSE(sent);
}

TEST_CASE_FIXTURE(Served, "a second program can't take the port") {
    serve();
    orrery::Server second(*hub, token);
    CHECK_FALSE(second.listen(port).ok());
    // Another program would ask with the library's own options, which on Windows let it share a port that doesn't refuse.
    httplib::Server other;
    CHECK_FALSE(other.bind_to_port("127.0.0.1", port));
}

TEST_CASE_FIXTURE(Served, "a command sent over HTTP gives the same result as one run in the hub") {
    serve();
    auto set = send("remy", "object.set", setting(lamp, "light.lumens", "450")).value();
    CHECK(set["was"] == Json(800.0));
    CHECK(set["seq"] == Json(1));
    // maker is taken out of the params on the way, so the log holds only what the method takes.
    auto change = send("kit", "changes", R"({"since": 0})").value()["changes"][0];
    CHECK(change["maker"] == Json("remy"));
    CHECK_FALSE(change["params"].has("maker"));
}

TEST_CASE_FIXTURE(Served, "a method error arrives with its code, path and wanted value") {
    serve();
    auto bad = send("remy", "object.set", setting(lamp, "light.lumens", "-1"));
    CHECK(bad.error().code == "range");
    CHECK(bad.error().path == "light.lumens");
    CHECK(bad.error().want == "at least 0.0");
    CHECK(bad.error().got == "-1");
    CHECK_FALSE(bad.error().detail.empty());
}

TEST_CASE_FIXTURE(Served, "malformed JSON and an unknown method get their JSON-RPC codes") {
    serve();
    CHECK(rpcCode(post(port, token, "{ not json")) == -32700);
    CHECK(rpcCode(post(port, token, R"({"jsonrpc":"2.0","id":1,"method":"object.fly","params":{"maker":"remy"}})")) == -32601);
    CHECK(rpcCode(post(port, token, R"({"jsonrpc":"2.0","id":1,"method":"status","params":{"maker":"remy","loud":1}})")) == -32000);
    auto unknown = send("remy", "object.fly");
    CHECK(unknown.error().code == "unknown");
    CHECK(unknown.error().path == "method");
    // A param that happens to be called method is a param like any other.
    CHECK(rpcCode(post(port, token, R"({"jsonrpc":"2.0","id":1,"method":"status","params":{"maker":"remy","method":1}})")) == -32000);
}

TEST_CASE_FIXTURE(Served, "JSON that isn't a request is refused and the server carries on") {
    serve();
    for (const char* body : {"[]", "7", "null", "\"status\"", "{}", R"([{"jsonrpc":"2.0","id":1,"method":"status"}])",
                             R"({"jsonrpc":"2.0","id":1,"method":7})", R"({"id":1,"method":"status"})"}) {
        CAPTURE(body);
        CHECK(rpcCode(post(port, token, body)) == -32600);
    }
    for (const char* params : {"[1]", "7", "\"remy\"", "null"}) {
        CAPTURE(params);
        CHECK(rpcCode(post(port, token, std::string(R"({"jsonrpc":"2.0","id":1,"method":"status","params":)") + params + "}")) == -32602);
    }
    // No params at all is a request with no maker, which the hub refuses.
    CHECK(rpcCode(post(port, token, R"({"jsonrpc":"2.0","id":1,"method":"status"})")) == -32000);
    auto answered = orrery::parse(post(port, token, R"({"jsonrpc":"2.0","id":"a7","method":"status","params":{"maker":"remy"}})").body);
    CHECK(answered.value()["id"] == Json("a7"));
    CHECK(send("remy", "status").ok());
}

TEST_CASE_FIXTURE(Served, "something thrown inside the hub comes back without its words") {
    bool armed = false;
    auto trapped = orrery::field("value", &Trap::value);
    auto read = trapped.read;
    trapped.read = [&armed, read](const void* at) {
        if (armed) throw std::runtime_error("secret words");
        return read(at);
    };
    schema.add<Trap>("trap", "", {trapped});
    serve();
    REQUIRE(send("remy", "object.add", "{\"id\": \"" + lamp + "\", \"component\": \"trap\"}").ok());

    armed = true;
    std::string asking = R"({"jsonrpc":"2.0","id":1,"method":"object.get","params":{"maker":"remy","id":")" + lamp + "\"}}";
    auto reply = post(port, token, asking);
    CHECK(rpcCode(reply) == -32603);
    CHECK(reply.body.find("secret words") == std::string::npos);
    auto failed = send("remy", "object.get", "{\"id\": \"" + lamp + "\"}");
    CHECK(failed.error().code == "invalid");
    CHECK(failed.error().path == "hub");

    armed = false;
    CHECK(send("remy", "object.get", "{\"id\": \"" + lamp + "\"}").ok());
}

TEST_CASE_FIXTURE(Served, "a command too big for the hub to read is refused") {
    serve();
    std::string huge(orrery::textLimit, 'a');
    CHECK(post(port, token, huge + "a").status == 413);
    auto refused = orrery::ask(port, token, {"object.set", Json::Map{{"id", lamp}, {"path", "name"}, {"value", huge}}, "remy"});
    CHECK(refused.error().code == "invalid");
    CHECK(refused.error().path == "params");
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Served, "connections that say nothing don't hold up a command") {
    serve();
    // More than there are threads, so that one thread to a connection would leave none.
    std::vector<std::unique_ptr<Silent>> silent;
    for (unsigned each = 0; each < std::thread::hardware_concurrency() + 20; each++) silent.push_back(std::make_unique<Silent>(port));
    auto start = orrery::platform::now();
    CHECK(send("remy", "status").ok());
    CHECK(since(start) < 1);
}

// Calls to changes sent at once, one more than there are places: the first answered, and the rest.
struct Waiters {
    orrery::Result<Json> first;
    std::vector<std::future<orrery::Result<Json>>> others;
};


// Sends the calls and gives back as soon as one of them is answered.
static Waiters waiters(const Served& served) {
    std::vector<std::future<orrery::Result<Json>>> calls;

    for (int each = 0; each <= waiterLimit; each++) {
        calls.push_back(std::async(std::launch::async, [&served, each] {
            return served.send("waiter " + std::to_string(each), "changes", R"({"since": 0, "wait": 30000})");
        }));
    }

    // Nothing is written while we look, so an early answer is a refusal, and by then every place
    // is taken. If none is refused, the first answer comes when its wait ends and the test fails.
    while (true) {
        for (auto call = calls.begin(); call != calls.end(); call++) {
            if (call->wait_for(std::chrono::milliseconds(1)) == std::future_status::ready) {
                auto first = call->get();
                calls.erase(call);

                return {std::move(first), std::move(calls)};
            }
        }
    }
}


TEST_CASE_FIXTURE(Served, "a seventeenth waiting call is busy while a write goes through") {
    serve();
    auto [refused, waiting] = waiters(*this);
    auto start = orrery::platform::now();
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "busy");
    CHECK(refused.error().path == "wait");
    // A call that won't wait takes none of the places.
    CHECK(send("otis", "changes", R"({"since": 0})").ok());
    CHECK(send("remy", "object.set", setting(lamp, "light.lumens", "450")).ok());
    CHECK(since(start) < 1);
    for (auto& each : waiting) {
        auto got = each.get();
        REQUIRE(got.ok());
        CHECK(got.value()["changes"].asList().size() == 1);
    }
    // The places are free again.
    CHECK(send("otis", "changes", R"({"since": 1, "wait": 10})").ok());
}

TEST_CASE_FIXTURE(Served, "stopping answers every waiting call long before its wait is up") {
    serve();
    auto [refused, waiting] = waiters(*this);
    REQUIRE_FALSE(refused.ok());

    auto start = orrery::platform::now();
    server->stop();
    for (auto& each : waiting) {
        auto got = each.get();
        REQUIRE(got.ok());
        CHECK(got.value()["changes"].asList().empty());
    }
    CHECK(since(start) < stopLimit);

    start = orrery::platform::now();
    CHECK(hub->run({"changes", orrery::parse(R"({"since": 0, "wait": 30000})").value(), "otis"}).ok());
    CHECK(since(start) < stopLimit);
}

TEST_CASE_FIXTURE(Served, "a server can be stopped twice and right after listening") {
    serve();
    server->stop();
    server->stop();
    for (int each = 0; each < 50; each++) {
        orrery::Server another(*hub, token);
        REQUIRE(another.listen().ok());
        another.stop();
        another.stop();
    }
    orrery::Server never(*hub, token);
    never.stop();
}

TEST_CASE_FIXTURE(Served, "ask says the token is stale when the hub has another one") {
    serve();
    auto refused = orrery::ask(port, "ffffffffffffffffffffffffffffffff", {"status", Json::Map{}, "remy"});
    CHECK(refused.error().code == "stale");
    CHECK(refused.error().path == "token");
}

TEST_CASE_FIXTURE(Served, "ask says there's no hub when nothing is listening") {
    serve();
    server->stop();
    auto refused = send("remy", "status");
    CHECK(refused.error().code == "notFound");
    CHECK(refused.error().path == "hub");
}

TEST_CASE("ask warns that a command may have gone in when no answer comes back") {
    // Headers that promise a body, and then the connection closes.
    Impostor silent([](const httplib::Request&, httplib::Response& response) {
        response.set_content_provider(10, "application/json", [](size_t, size_t, httplib::DataSink&) { return false; });
    });
    auto refused = orrery::ask(silent.port, token, {"status", Json::Map{}, "remy"});
    CHECK(refused.error().code == "busy");
    CHECK(refused.error().path == "hub");
    CHECK(refused.error().detail.find("may have gone in") != std::string::npos);
}

TEST_CASE("ask refuses an answer that isn't the hub's") {
    for (const char* body : {"hello", "{}", "[1]", R"({"jsonrpc":"2.0","id":1})", R"({"jsonrpc":"2.0","id":1,"error":{"code":-1}})"}) {
        CAPTURE(body);
        Impostor other([body](const httplib::Request&, httplib::Response& response) { response.set_content(body, "text/plain"); });
        auto refused = orrery::ask(other.port, token, {"status", Json::Map{}, "remy"});
        CHECK(refused.error().code == "invalid");
        CHECK(refused.error().path == "hub");
    }
    Impostor missing([](const httplib::Request&, httplib::Response& response) { response.status = 404; });
    CHECK(orrery::ask(missing.port, token, {"status", Json::Map{}, "remy"}).error().code == "invalid");
}

TEST_CASE_FIXTURE(Served, "eight makers writing at once leave the files matching the hub") {
    serve();
    std::vector<std::future<std::vector<orrery::Result<Json>>>> makers;
    for (int maker = 0; maker < 8; maker++)
        makers.push_back(std::async(std::launch::async, [this, maker] {
            const std::string name = "maker " + std::to_string(maker), lumens = std::to_string(100 + maker);
            std::vector<orrery::Result<Json>> answers;
            for (int round = 0; round < 10; round++) {
                // All eight on one value, one of them only if it's unchanged, and one object each.
                answers.push_back(send(name, "object.set", setting(lamp, "light.lumens", lumens)));
                answers.push_back(
                    send(name, "object.set", "{\"id\": \"" + lamp + "\", \"path\": \"light.lumens\", \"value\": 800, \"expect\": 800}"));
                answers.push_back(send(name, "object.create", "{\"scene\": \"" + scene.text() + "\", \"name\": \"" + name + "\"}"));
                // Half of them rename the door until another maker deletes it.
                answers.push_back(maker == 3 && round == 5 ? send(name, "object.delete", "{\"id\": \"" + door + "\"}")
                                                           : send(name, "object.set", setting(door, "name", "\"" + name + "\"")));
            }
            return answers;
        }));

    uint64_t applied = 0;
    for (auto& maker : makers)
        for (const auto& answer : maker.get()) {
            if (answer.ok()) {
                applied++;
                continue;
            }
            CAPTURE(answer.error().detail);
            // A stale set and a door that has gone are the hub refusing. Anything else is a command nobody can account for.
            const bool refused = answer.error().code == "stale" || answer.error().code == "notFound";
            CHECK(refused);
            CHECK(answer.error().path != "hub");
        }
    CHECK(hub->seq() == applied);
    CHECK(reloaded() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Served, "two editors joining at once under one name get two names") {
    serve();

    // A join holds a name for cameraLife, so two that a busy machine kept further apart may rightly
    // share one. Such a round says nothing, and the next goes by another name.
    bool judged = false;
    for (int round = 0; round < 20 && !judged; round++) {
        const std::string wanted = "alex" + std::string(round, 'x');
        auto join = [this, wanted] { return send(wanted, "presence.join").value()["maker"].asText(); };

        const double began = orrery::platform::now();
        auto first = std::async(std::launch::async, join);
        auto second = std::async(std::launch::async, join);
        std::vector<std::string> names{first.get(), second.get()};
        judged = orrery::platform::now() - began < orrery::cameraLife;

        if (judged) {
            std::ranges::sort(names);
            CHECK(names == std::vector<std::string>{wanted, wanted + " 2"});
        }
    }
    CHECK(judged);
}

TEST_CASE_FIXTURE(Served, "eight makers telling at once all show in each other's list") {
    serve();

    // Each tells its own number as where it looks, so that a crossed answer would show.
    auto tell = [this](int maker) {
        const std::string camera =
            "{\"centre\": [" + std::to_string(maker) + ", 0, 0], \"distance\": 5, \"turn\": 0, \"tilt\": 30, \"angle\": 60}";
        return send("maker " + std::to_string(maker), "presence.tell", "{\"camera\": " + camera + "}");
    };

    std::vector<std::future<int>> makers;
    for (int maker = 0; maker < 8; maker++) {
        makers.push_back(std::async(std::launch::async, [tell, maker] {
            int answered = 0;
            for (int round = 0; round < 50; round++) {
                answered += tell(maker).ok();
            }
            return answered;
        }));
    }

    // Somebody writes to the scene the whole time.
    for (int round = 0; round < 50; round++) {
        CHECK(send("remy", "object.set", setting(lamp, "light.lumens", std::to_string(100 + round))).ok());
    }
    for (auto& maker : makers) {
        CHECK(maker.get() == 50);
    }

    for (int maker = 0; maker < 8; maker++) {
        const auto others = tell(maker).value()["makers"];
        CHECK_FALSE(others.has("maker " + std::to_string(maker)));
        for (int other = 0; other < 8; other++) {
            if (other == maker) {
                continue;
            }
            const auto& seen = others["maker " + std::to_string(other)];
            REQUIRE(seen.isMap());
            // A camera goes quiet after three seconds, which a busy machine can take.
            if (seen.has("camera")) {
                CHECK(seen["camera"]["centre"][0] == Json(other));
            }
        }
    }
    CHECK(reloaded() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Served, "a long list and its notices come over ask in answers that can all be read") {
    serve();
    REQUIRE(send("ada", "object.set", setting(lamp, "light.lumens", "450")).ok());
    REQUIRE(send("bob", "object.set", setting(lamp, "light.lumens", "300")).ok());
    // Three names of 3 MiB, where an answer holds two.
    for (char letter : {'a', 'b', 'c'}) {
        const std::string name = "\"" + std::string(orrery::textLimit * 3 / 8, letter) + "\"";
        REQUIRE(send("bob", "object.set", setting(door, "name", name)).ok());
    }

    Json since = 0;
    std::vector<int64_t> seqs;
    size_t told = 0;
    bool more = true;
    while (more) {
        auto answer = orrery::ask(port, token, {"changes", Json::Map{{"since", since}}, "ada"});
        REQUIRE(answer.ok());
        REQUIRE_FALSE(answer.value()["changes"].asList().empty());
        for (const auto& change : answer.value()["changes"].asList()) {
            seqs.push_back(change["seq"].asInt());
        }
        told += answer.value()["notices"].asList().size();
        since = answer.value()["seq"];
        more = answer.value().has("more");
    }

    CHECK(seqs == std::vector<int64_t>{1, 2, 3, 4, 5});
    CHECK(told == 1);
}
