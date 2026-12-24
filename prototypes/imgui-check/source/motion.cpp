#include "motion.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

// The longest step a spring takes at once, in seconds, so it doesn't jump after a frame that came late. The page has the same.
static constexpr double longest = 0.05;

struct Passage {
    float from, to, at;
    double start;
    // Milliseconds.
    float lasting;
};

static std::unordered_map<ImGuiID, Passage> passages;
static double moment = 0, step = 0, sleep = 0;
static bool calm = false;

void motion::begin(double now, bool still) {
    // After a rest nothing was on its way, and the time spent sleeping isn't time spent moving.
    step = sleep > 0 ? 0 : std::min(longest, now - moment);
    moment = now;
    calm = still;
    sleep = std::numeric_limits<double>::infinity();
}

double motion::now() { return moment; }
bool motion::still() { return calm; }
void motion::busy() { sleep = 0; }
void motion::wake(double after) { sleep = std::min(sleep, after); }
double motion::rest() { return sleep; }

// How far along a curve is once `part` of its time has gone.
static float along(const motion::Curve& curve, float part) {
    auto place = [](float one, float two, float at) { return 3 * (1 - at) * (1 - at) * at * one + 3 * (1 - at) * at * at * two + at * at * at; };
    float low = 0, high = 1;
    for (int turn = 0; turn < 16; turn++) {
        float middle = (low + high) / 2;
        (place(curve.x1, curve.x2, middle) < part ? low : high) = middle;
    }
    return place(curve.y1, curve.y2, high);
}

float motion::ease(ImGuiID id, float goal, float lasting, Curve curve) {
    auto& passage = passages.try_emplace(id, Passage{goal, goal, goal, moment, 0}).first->second;
    if (goal != passage.to) {
        // Turned back halfway, it takes half as long to return, as CSS has it.
        if (goal == passage.from) lasting *= (passage.at - passage.from) / (passage.to - passage.from);
        passage = {passage.at, goal, passage.at, moment, lasting};
    }
    if (calm || lasting <= 0) passage.lasting = 0;
    float part = passage.lasting > 0 ? float((moment - passage.start) * 1000 / passage.lasting) : 1;
    if (part >= 1) return passage.at = passage.to;
    busy();
    return passage.at = passage.from + (passage.to - passage.from) * along(curve, part);
}

// The exact path of a spring that settles without swinging past, as in stage.js.
void motion::pull(Spring& spring, float goal) {
    if (spring.at == goal && !spring.speed) return;
    float seconds = float(step), off = spring.at - goal, push = spring.speed + spring.pull * off, fade = std::exp(-spring.pull * seconds);
    spring.at = goal + (off + push * seconds) * fade;
    spring.speed = (spring.speed - spring.pull * push * seconds) * fade;
    if (calm || (std::abs(spring.at - goal) < 0.0005f && std::abs(spring.speed) < 0.005f)) spring = {goal, 0, spring.pull};
    else busy();
}
