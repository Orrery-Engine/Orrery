#include "link/ask.h"

#include <httplib.h>

#include <chrono>

namespace orrery {

// Longer than the 30 s a call to changes can wait, with room for the hub to lay the answer out.
constexpr std::chrono::seconds readLimit{40};
// The hub is on this machine and takes a connection at once. Windows needs about 2 s to say that nothing is listening.
constexpr std::chrono::seconds connectLimit{5};

Result<Json> ask(int port, std::string_view token, const Command& command) {
    Json params = command.params;
    params["maker"] = command.maker;
    const auto body = write(Json::Map{{"jsonrpc", "2.0"}, {"id", 1}, {"method", command.method}, {"params", std::move(params)}});

    if (body.size() > textLimit)
        return Error{"invalid", "params", "The command is too big to send. Make its values smaller.",
                     "at most " + std::to_string(textLimit) + " bytes", std::to_string(body.size()) + " bytes"};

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
