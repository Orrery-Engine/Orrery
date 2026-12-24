#include "core/jobs.h"

#include <TaskScheduler.h>

#include <cstdint>
#include <windows.h>

namespace orrery {

// How many threads besides enkiTS's own, and whichever called first, can share work out at the same moment. A hub has its
// server threads and a file watcher to fit. Any beyond this do their own work alone.
static constexpr uint32_t externalSlots = 8;

static enki::TaskScheduler& scheduler() {
    struct Started {
        enki::TaskScheduler tasks;
        Started() {
            auto config = tasks.GetConfig();
            config.numExternalTaskThreads = externalSlots;
            tasks.Initialize(config);
        }
    };
    static Started started;
    return started.tasks;
}

void each(size_t count, const std::function<void(size_t)>& work) {
    auto& tasks = scheduler();

    // enkiTS keeps a slot for each thread that adds work, and adding from a thread without one writes far outside its
    // array. A slot is borrowed for this call only, so threads that come and go don't use them up.
    bool borrowed = tasks.GetThreadNum() == enki::NO_THREAD_NUM;
    if (borrowed && !tasks.RegisterExternalTaskThread()) {
        for (size_t index = 0; index < count; index++) work(index);
        return;
    }

    // noexcept, because an exception leaving the calling thread would destroy the set while other threads still run it.
    enki::TaskSet set(static_cast<uint32_t>(count), [&](enki::TaskSetPartition range, uint32_t) noexcept {
        for (auto index = range.start; index < range.end; index++) work(index);
    });
    tasks.AddTaskSetToPipe(&set);
    tasks.WaitforTask(&set);

    if (borrowed) tasks.DeRegisterExternalTaskThread();
}

} // namespace orrery
