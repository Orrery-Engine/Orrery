#pragma once

#include "command/command.h"
#include "hub/hub.h"

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

namespace httplib {
class Server;
}

namespace orrery {

// The hub's door for other programs: JSON-RPC 2.0 over POST /rpc, on 127.0.0.1 only and only for whoever has the token.
class Server {
public:
    Server(Hub& hub, std::string token); // the hub has to outlive this
    ~Server();

    Result<int> listen(int port = 0); // binds 127.0.0.1, returns the port chosen
    void stop();                      // answers whoever is waiting in changes, and the hub waits for nobody after it

private:
    Hub& hub;
    std::string token;
    std::unique_ptr<httplib::Server> http; // keeps httplib.h, which brings in windows.h, out of whoever includes this
    std::atomic<int> waiting = 0;          // calls to changes that may be waiting
    std::thread listener;
    int port = 0; // the one bound, which tells our own origin from a web page's
};

// Sends one command to the hub listening on port, and gives what Hub::run gave there.
Result<Json> ask(int port, std::string_view token, const Command& command);

} // namespace orrery
