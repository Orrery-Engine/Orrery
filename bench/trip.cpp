// How long a command takes to be answered by a hub, from one sender and from eight at once.

#include "bench/bench.h"
#include "bench/scene.h"
#include "bench/served.h"
#include "core/platform.h"
#include "link/ask.h"

#include <latch>
#include <optional>
#include <thread>

namespace orrery::bench {

// The objects in the scene, and the commands one sender sends one after another.
constexpr int objects = 10000;
constexpr int commands = 10000;
// The senders at once, and what each sends. ask opens a connection for every command, and Windows
// holds a closed one's port for a while out of 16,384, so there isn't room for many more.
constexpr int senders = 8;
constexpr int share = 500;


// Sets the lumens of one object after another, and gives back the ms each answer took. number
// counts across the whole benchmark, so that no value is one the object has and each one writes.
static Result<std::vector<double>> send(
    const Address& address,
    const std::vector<Id>& targets,
    int first,
    int count
) {
    std::vector<double> times;

    for (int number = first; number < first + count; number++) {
        Json params = Json::Map{{"id", targets[number % targets.size()].text()},
                                {"path", "light.lumens"},
                                {"value", 1000.0 + number}};
        Command command{"object.set", std::move(params), "bench"};

        double started = platform::now();
        auto answer = ask(address.port, address.token, command);
        double answered = platform::now();

        // One refusal fails the lot, as its time would be for something that didn't happen.
        if (!answer.ok()) {
            return answer.error();
        }

        times.push_back((answered - started) * 1000);
    }

    return times;
}


// The median and 99th percentile of one sender's trips, then of eight senders' together.
Result<Figures> roundTrip() {
    Scratch scratch;
    auto level = generate(scratch.folder, objects);
    if (!level.ok()) {
        return level.error();
    }

    auto hub = serve(scratch.folder);
    if (!hub.ok()) {
        return hub.error();
    }

    const auto& address = hub.value().address;
    const auto& targets = level.value().objects;

    auto alone = send(address, targets, 0, commands);
    if (!alone.ok()) {
        return alone.error();
    }

    // Each sender has numbers of its own, and so objects of its own.
    std::latch ready(senders);
    std::vector<std::optional<Result<std::vector<double>>>> sent(senders);
    {
        std::vector<std::jthread> threads;
        for (int each = 0; each < senders; each++) {
            threads.emplace_back([&, each] {
                ready.arrive_and_wait();
                sent[each] = send(address, targets, commands + each * share, share);
            });
        }
    }

    std::vector<double> together;
    for (const auto& each : sent) {
        if (!each->ok()) {
            return each->error();
        }

        together.insert(together.end(), each->value().begin(), each->value().end());
    }

    return Figures{{"median", median(alone.value())},
                   {"p99", percentile(alone.value(), 99)},
                   {"eightMedian", median(together)},
                   {"eightP99", percentile(together, 99)}};
}

} // namespace orrery::bench
