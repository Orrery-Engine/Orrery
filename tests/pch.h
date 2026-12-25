// Standard headers compiled once for all the tests. A file still includes what it uses. httplib.h stays
// out, as it brings Windows' macros with it, and one called `near` breaks a test with a function of that name.
#pragma once

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>
