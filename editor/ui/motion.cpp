// CSS transitions, on a clock that the frames move on.
#include "ui/motion.h"

#include <unordered_map>

namespace orrery::ui {

// Halvings of the time when a curve is solved for it. Sixteen come within a 65,000th.
constexpr int halvings = 16;

constexpr double milliseconds = 1000;


// A value on its way.
struct Passage {
    float from, to, at;
    double start;  // on the clock below
    float lasting; // milliseconds
    int frame;     // the last one that asked for it
};

static std::unordered_map<ImGuiID, Passage> passages;

static double clock = 0; // seconds of every frame so far
static int frame = 0;
static bool calm = false;
static bool busy = false;


float motion::along(const Curve& curve, float part) {
    // One side of the curve, which runs from 0 to 1 between its two handles.
    auto side = [](float one, float two, float at) {
        float left = 1 - at;
        return 3 * left * left * at * one + 3 * left * at * at * two + at * at * at;
    };

    float low = 0;
    float high = 1;

    for (int turn = 0; turn < halvings; turn++) {
        float middle = (low + high) / 2;
        if (side(curve.x1, curve.x2, middle) < part) {
            low = middle;
        } else {
            high = middle;
        }
    }

    return side(curve.y1, curve.y2, high);
}


void motion::begin(double seconds, bool still) {
    // A control that comes back would slide from wherever it was left, and the list would only grow.
    std::erase_if(passages, [](const auto& each) { return each.second.frame != frame; });

    clock += seconds;
    frame++;
    calm = still;
    busy = false;
}


float motion::ease(ImGuiID id, float goal, float lasting, const Curve& curve) {
    Passage arrived{goal, goal, goal, clock, 0, frame};
    Passage& passage = passages.try_emplace(id, arrived).first->second;
    passage.frame = frame;

    if (goal != passage.to) {
        // Turned back halfway, it takes half as long to return, as CSS has it.
        if (goal == passage.from) {
            lasting *= (passage.at - passage.from) / (passage.to - passage.from);
        }
        passage = {passage.at, goal, passage.at, clock, lasting, frame};
    }

    double gone = (clock - passage.start) * milliseconds;
    if (calm || gone >= passage.lasting) {
        // Its time is taken away, or a movement cut short would carry on if they were turned back on.
        passage.lasting = 0;
        passage.at = passage.to;
        return passage.at;
    }

    busy = true;
    float share = along(curve, float(gone / passage.lasting));
    passage.at = passage.from + (passage.to - passage.from) * share;
    return passage.at;
}


bool motion::moving() { return busy; }

} // namespace orrery::ui
