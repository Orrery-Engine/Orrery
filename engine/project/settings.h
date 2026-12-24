#pragma once

#include "describe/describe.h"

#include <string_view>
#include <vector>

namespace orrery {

// What a topic of settings holds, described the way a component's fields are. None for a topic the engine doesn't know.
std::vector<Field> fields(std::string_view topic);

} // namespace orrery
