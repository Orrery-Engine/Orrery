// The benchmarks there are, their budgets, and what's printed for each. A new one is a file with
// one function in it, declared and entered in the table here. orrery links no graphics, which
// tests/links.ps1 checks, so a benchmark that draws starts orrery-run or the editor and reads what
// it prints.

#include "bench/bench.h"
#include "core/json.h"

#include <cstdio>
#include <system_error>

namespace orrery::bench {

Result<Figures> hubMemory();
Result<Figures> roundTrip();
Result<Figures> runnerStart();
Result<Figures> rebuild();
Result<Figures> liveEdit();
Result<Figures> firstCapture();
Result<Figures> laterCapture();
Result<Figures> shaderReload();


struct Benchmark {
    const char* name;
    const char* unit;
    Figures budgets;
    Result<Figures> (*measure)();
};

// The budgets are the design's, spec rule 10, and for captures and shaders the stage 1 plan's.
// liveEdit has none, as the design's 100 ms is to a window and this stops at the tick.
static const Benchmark table[] = {
    {"hubMemory", "MB", {{"memory", 200}}, hubMemory},
    {"roundTrip", "ms", {{"median", 1}, {"p99", 16.6}}, roundTrip},
    {"runnerStart", "ms", {{"median", 300}}, runnerStart},
    {"rebuild", "s", {{"median", 5}}, rebuild},
    {"liveEdit", "ms", {}, liveEdit},
    {"firstCapture", "ms", {{"median", 1500}}, firstCapture},
    {"laterCapture", "ms", {{"median", 50}}, laterCapture},
    {"shaderReload", "ms", {{"median", 1000}}, shaderReload},
};


// Figures as JSON.
static Json listed(const Figures& figures) {
    Json::Map map;
    for (const auto& [name, figure] : figures) {
        map.emplace(name, figure);
    }

    return map;
}


// The names to choose from, as a sentence lists them.
static std::string names() {
    std::string said;
    for (const auto& each : table) {
        said += std::string(each.name) + ", ";
    }

    return said + "or all";
}


int run(std::string_view wanted, int (*refuse)(const Error&)) {
    bool all = wanted.empty() || wanted == "all";

    bool known = all;
    for (const auto& each : table) {
        known = known || wanted == each.name;
    }
    if (!known) {
        std::string detail = "There's no benchmark by that name. Ask for " + names() + ".";
        return refuse({"unknown", "name", detail, names(), std::string(wanted)});
    }

    std::error_code failed;
    if (!std::filesystem::is_regular_file("CMakePresets.json", failed) || !std::filesystem::is_directory(built, failed)) {
        return refuse({"notFound", "build/dev", "Run this from the repository's root, as tools/dev.ps1 bench does.", "", ""});
    }

    int code = 0;
    for (const auto& each : table) {
        if (!all && wanted != each.name) {
            continue;
        }

        auto measured = each.measure();
        if (!measured.ok()) {
            code = refuse(measured.error());
            continue;
        }

        bool pass = meets(measured.value(), each.budgets);
        if (!pass) {
            code = 1;
        }

        Json said = Json::Map{{"budget", listed(each.budgets)},
                              {"measured", listed(measured.value())},
                              {"name", each.name},
                              {"pass", pass},
                              {"unit", each.unit}};
        std::fputs(write(said).c_str(), stdout);
        std::fflush(stdout);
    }

    return code;
}

} // namespace orrery::bench
