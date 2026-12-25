// Headers compiled once for all the tests. A file still includes what it uses.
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

// Only the tests that start a server use it, and they're the slowest to compile. It brings Windows'
// headers into every test file with it.
#include <httplib.h>
