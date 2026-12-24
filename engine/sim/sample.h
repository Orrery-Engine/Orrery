#pragma once

#include "describe/describe.h"
#include "sim/sim.h"

namespace orrery {

// Registers the velocity and wander components and their systems. Both systems move a transform, so builtin has to be
// registered in the schema too.
void sample(Schema& schema, Sim& sim);

} // namespace orrery
