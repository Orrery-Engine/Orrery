// orrery bench, which measures the budgets of spec rule 10, and the arithmetic over its figures.
#pragma once

#include "core/error.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace orrery::bench {

// What one benchmark measured, or its budgets, each figure under its name.
using Figures = std::map<std::string, double>;

// Where the programs being measured are, from the repository's root.
inline const std::filesystem::path built = "build/dev";

// The middle of the times, or of the middle two when their count is even. Takes at least one.
double median(std::vector<double> times);

// The nearest rank: the smallest time that at least percent in 100 are at or under. Takes at least
// one.
double percentile(std::vector<double> times, int percent);

// Whether every figure with a budget is at or under it.
bool meets(const Figures& measured, const Figures& budgets);

// Runs one benchmark by name, or all of them for an empty name or all, and prints each as it ends.
// Errors go to refuse. Gives back the exit code.
int run(std::string_view wanted, int (*refuse)(const Error&));

} // namespace orrery::bench
