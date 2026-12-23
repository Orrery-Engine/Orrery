#include "hub/server.h"

#include <httplib.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <exception>
#include <utility>

namespace orrery {

// How many calls to changes may wait at once. The next is told the hub is busy, or writers could run out of threads.
constexpr int waiterLimit = 16;

// In bytes. parse reads no text longer than this, so holding more of a request would be for nothing.
constexpr size_t bodyLimit = textLimit;
// Longer than the 30 s a call to changes can wait, with room for the hub to lay the answer out.
constexpr std::chrono::seconds readLimit{40};
// The hub is on this machine and takes a connection at once. Windows needs about 2 s to say that nothing is listening.
constexpr std::chrono::seconds connectLimit{5};

// The numbers JSON-RPC 2.0 gives a request that fails before or outside its method, and the one for a method's own refusal.
constexpr int malformed = -32700, notRequest = -32600, noMethod = -32601, badParams = -32602, broke = -32603, refused = -32000;

// Looks at every byte, so that how long a wrong guess takes doesn't say how much of it was right.
static bool same(std::string_view given, std::string_view wanted) {
    if (given.size() != wanted.size()) return false;
    unsigned char differs = 0;
    for (size_t each = 0; each < given.size(); each++) differs |= static_cast<unsigned char>(given[each] ^ wanted[each]);
    return differs == 0;
}

static Json failure(const Json& id, int code, const Error& error) {
    Json data = Json::Map{{"code", error.code}, {"path", error.path}, {"detail", error.detail}, {"want", error.want}, {"got", error.got}};
    return Json::Map{{"jsonrpc", "2.0"}, {"id", id}, {"error", Json::Map{{"code", code}, {"message", error.detail}, {"data", data}}}};
}

// What goes back for the body of one request.
static Json answer(Hub& hub, std::atomic<int>& waiting, const std::string& body) {
    auto request = parse(body);
    if (!request.ok()) return failure({}, malformed, request.error());

    const Json& asked = request.value();
    const Json& id = asked["id"];
    if (asked["jsonrpc"] != Json("2.0") || !asked["method"].isText())
        return failure(id, notRequest, {"invalid", "", "That isn't a JSON-RPC 2.0 request with a method.", "", ""});
    if (asked.has("params") && !asked["params"].isMap())
        return failure(id, badParams, {"invalid", "params", "Params are named, in a map.", "a map", ""});

    Command command{asked["method"].asText(), asked.has("params") ? asked["params"] : Json(Json::Map()), ""};
    command.maker = std::as_const(command.params)["maker"].asText();
    command.params.erase("maker");

    // A place is taken for each call that may wait, so that waiters can never hold every thread.
    const bool waits = command.method == "changes" && std::as_const(command.params)["wait"].asInt() > 0;
    if (waits && waiting++ >= waiterLimit) {
        waiting--;
        return failure(id, refused,
                       {"busy", "wait", "Too many calls are waiting. Wait less, or ask again when one has ended.",
                        "at most " + std::to_string(waiterLimit) + " waiting", ""});
    }

    Json reply;
    try {
        auto ran = hub.run(command);
        if (ran.ok()) {
            reply = Json::Map{{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(ran.value())}};
        } else {
            // A param called method is refused with the same code and path as a method nobody has.
            const auto& error = ran.error();
            bool unknown = error.code == "unknown" && error.path == "method" && !command.params.has("method");
            reply = failure(id, unknown ? noMethod : refused, error);
        }
    } catch (...) {
        // What was thrown stays here, as its text can hold anything.
        reply = failure(id, broke,
                        {"invalid", "hub",
                         "The hub failed while running this. The command may have gone in, so look before sending it again.", "", ""});
    }
    if (waits) waiting--;
    return reply;
}

Server::Server(Hub& hub, std::string token) : hub(hub), token(std::move(token)), http(std::make_unique<httplib::Server>()) {
    // A waiting call holds its thread, and these many more can wait while every core still has one to work with.
    const size_t threads = std::thread::hardware_concurrency() + waiterLimit;
    http->new_task_queue = [threads] { return new httplib::ThreadPool(threads); };
    // Windows would otherwise let a second program bind the same port and be sent requests with the token in them.
    http->set_socket_options([](socket_t socket) { httplib::set_socket_opt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1); });
    // A connection with nothing to say, open between requests or not yet through its first, holds no thread.
    http->set_keep_alive_parking(true);
    http->set_payload_max_length(bodyLimit);
    // Before the body is read, so that a stranger can't make the hub hold a large one.
    http->set_pre_routing_handler([this](const httplib::Request& request, httplib::Response& response) {
        const auto origin = request.get_header_value("Origin"), here = ":" + std::to_string(this->port);
        if (request.has_header("Origin") && origin != "http://127.0.0.1" + here && origin != "http://localhost" + here)
            response.status = httplib::StatusCode::Forbidden_403;
        else if (!same(request.get_header_value("Authorization"), "Bearer " + this->token))
            response.status = httplib::StatusCode::Unauthorized_401;
        else
            return httplib::Server::HandlerResponse::Unhandled;
        return httplib::Server::HandlerResponse::Handled;
    });
    http->Post("/rpc", [this](const httplib::Request& request, httplib::Response& response) {
        response.set_content(write(answer(this->hub, waiting, request.body)), "application/json");
    });
}

Server::~Server() { stop(); }

Result<int> Server::listen(int wanted) {
    int bound = wanted ? (http->bind_to_port("127.0.0.1", wanted) ? wanted : -1) : http->bind_to_any_port("127.0.0.1");
    if (bound < 0) return Error{"taken", "port", "The port couldn't be bound. Another program may have it.", "", std::to_string(wanted)};
    port = bound;
    listener = std::thread([this] { http->listen_after_bind(); });
    // So that a stop from here on finds the loop there to end.
    http->wait_until_ready();
    return bound;
}

void Server::stop() {
    if (!listener.joinable()) return;
    // Before the threads are joined, or a call waiting in changes would hold that up for as long as it was told to wait.
    hub.release();
    http->stop();
    listener.join();
}

Result<Json> ask(int port, std::string_view token, const Command& command) {
    Json params = command.params;
    params["maker"] = command.maker;
    const auto body = write(Json::Map{{"jsonrpc", "2.0"}, {"id", 1}, {"method", command.method}, {"params", std::move(params)}});

    if (body.size() > bodyLimit)
        return Error{"invalid", "params", "The command is too big to send. Make its values smaller.",
                     "at most " + std::to_string(bodyLimit) + " bytes", std::to_string(body.size()) + " bytes"};

    httplib::Client client("127.0.0.1", port);
    client.set_connection_timeout(connectLimit);
    client.set_read_timeout(readLimit);
    auto got = client.Post("/rpc", {{"Authorization", "Bearer " + std::string(token)}}, body, "application/json");

    if (!got) {
        if (got.error() == httplib::Error::Connection || got.error() == httplib::Error::ConnectionTimeout)
            return Error{"notFound", "hub", "No hub is listening there. Start one, or read hub.json again.", "", ""};
        return Error{"busy", "hub", "No answer came back, and the command may have gone in. Look before sending it again.", "", ""};
    }
    if (got->status == httplib::StatusCode::Unauthorized_401)
        return Error{"stale", "token", "The hub there has another token. Read hub.json again and load from the start.", "", ""};

    // A long log or a very large scene can give more than parse reads.
    if (got->body.size() > textLimit)
        return Error{"invalid", "hub", "The answer is over 8 MiB, more than can be read. Ask for less, such as changes from a later since.",
                     "", ""};

    auto reply = parse(got->body);
    if (got->status == httplib::StatusCode::OK_200 && reply.ok()) {
        const Json& said = reply.value();
        const Json& data = said["error"]["data"];
        if (said["jsonrpc"] == Json("2.0") && data["code"].isText())
            return Error{data["code"].asText(), data["path"].asText(), data["detail"].asText(), data["want"].asText(),
                         data["got"].asText()};
        if (said["jsonrpc"] == Json("2.0") && said.has("result")) return said["result"];
    }
    return Error{"invalid", "hub", "What answered there wasn't the hub. Read hub.json again.", "", ""};
}

} // namespace orrery
