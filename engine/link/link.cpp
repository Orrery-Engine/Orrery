#include "link/link.h"

#include "link/ask.h"

#include <chrono>
#include <iterator>
#include <utility>

namespace orrery {

// In milliseconds, how long one call waits at the hub. Letting go of a link can take this long. Each call opens a new
// connection, so a much shorter wait would use up Windows's ports when several runners have nothing to hear.
constexpr int waitTime = 250;
// How long a link that was told the hub is busy leaves it alone, for the same reason.
constexpr std::chrono::milliseconds retryPause{250};

Link::Link(int port, std::string token, uint64_t since, std::string maker)
    : port(port), token(std::move(token)), maker(std::move(maker)),
      thread([this, since](std::stop_token stop) { follow(std::move(stop), since); }) {}

Result<std::vector<Change>> Link::take() {
    std::lock_guard lock(guard);
    if (arrived.empty() && lost) return *lost;
    return std::exchange(arrived, {});
}

void Link::follow(std::stop_token stop, uint64_t since) {
    // Only so many calls may wait at the hub, and others can hold every place for good. A call that won't wait takes none,
    // so one of those follows each busy.
    bool turnedAway = false;
    while (!stop.stop_requested()) {
        auto answer = ask(port, token, {"changes", Json::Map{{"since", since}, {"wait", turnedAway ? 0 : waitTime}}, maker});
        turnedAway = !answer.ok() && answer.error().code == "busy";
        if (!answer.ok()) {
            std::unique_lock lock(guard);
            if (answer.error().code != "busy") {
                lost = answer.error();
                return;
            }
            pause.wait_for(lock, stop, retryPause, [] { return false; });
            continue;
        }

        // Read out before the lock is taken, so that take never waits for a long answer to be copied.
        const Json& said = answer.value();
        std::vector<Change> heard;
        for (const auto& each : said["changes"].asList()) {
            const auto scene = Id::parse(each["scene"].asText());
            heard.push_back({static_cast<uint64_t>(each["seq"].asInt()), each["maker"].asText(), each["method"].asText(), each["params"],
                             scene.ok() ? scene.value() : Id{}});
        }
        since = static_cast<uint64_t>(said["seq"].asInt());

        std::lock_guard lock(guard);
        arrived.insert(arrived.end(), std::make_move_iterator(heard.begin()), std::make_move_iterator(heard.end()));
    }
}

} // namespace orrery
