#include "sim/sim.h"

#include "core/hash.h"

#include <algorithm>
#include <stdexcept>

namespace orrery {

Sim::Sim(World& world, const Commands& commands, Prefabs& prefabs, uint64_t seed, int tickRate)
    : scene(world), commands(commands), prefabs(prefabs), numbers(seed), tickRate(tickRate) {}

void Sim::add(std::string name, std::function<void(Sim&)> system) {
    if (std::ranges::any_of(systems, [&](const auto& added) { return added.first == name; }))
        throw std::logic_error("There is already a system called " + name + ".");
    systems.emplace_back(std::move(name), std::move(system));
}

void Sim::press(std::string_view action, double value) { presses.insert_or_assign(std::string(action), value); }

double Sim::held(std::string_view action) const {
    auto found = presses.find(action);
    return found == presses.end() ? 0.0 : found->second;
}

void Sim::edit(Command command) { waiting.push_back(std::move(command)); }

void Sim::emit(std::string name, Id about, Json data) { log.push_back({count, std::move(name), about, std::move(data)}); }

void Sim::step() {
    count++;

    // Taken out first, so that an edit made while these are applied or by a system waits for the next tick.
    for (const auto& command : std::exchange(waiting, {})) {
        // The simulation's own numbers, so an object made with no ID gets the same one in a replay.
        auto applied = commands.apply(scene, command, numbers);
        if (applied.ok()) {
            // Kept before the next command, which may place it.
            if (const auto& prefab = applied.value().prefab) prefabs.emplace(prefab->id, *prefab);
            continue;
        }

        const auto& error = applied.error();
        auto named = Id::parse(command.params["id"].asText());
        Json::Map data{
            {"method", command.method}, {"maker", command.maker}, {"code", error.code}, {"path", error.path}, {"detail", error.detail}};
        emit("edit.refused", named.ok() ? named.value() : Id{}, std::move(data));
    }

    for (const auto& [name, system] : systems) system(*this);
}

uint64_t Sim::hash() const { return fnv(hex(orrery::hash(scene)) + hex(count) + hex(numbers.state())); }

} // namespace orrery
