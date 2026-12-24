#pragma once

#include <cstddef>
#include <functional>

namespace orrery {

// Calls work once for every index below count, shared across the cores, and returns when all of them are done. Any thread
// may call it, work included. work mustn't throw. A thread waiting here may run another caller's work, so don't call this
// while holding a lock that any work might take.
void each(size_t count, const std::function<void(size_t)>& work);

} // namespace orrery
