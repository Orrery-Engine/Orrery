#pragma once

#include "command/command.h"

#include <string_view>

namespace orrery {

// Sends one command to the hub listening on port, and gives what Hub::run gave there.
Result<Json> ask(int port, std::string_view token, const Command& command);

} // namespace orrery
