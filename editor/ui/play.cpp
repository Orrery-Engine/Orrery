// Playing a script's steps into the editor, on a clock of their own.
#include "ui/script.h"

#include "ui/due.h"
#include "ui/input.h"

#include <algorithm>
#include <optional>
#include <string>

namespace orrery::ui {

using script::Step;
using window::Input;

// Seconds between the frames of a wait, which is 60 a second.
constexpr double tick = 1 / 60.0;

// Seconds too few to be a tick of their own, left over from adding ticks up.
constexpr double sliver = 1e-9;


Result<Ok> script::play(std::span<const Step> steps, const std::function<void(const Input&)>& hear,
                        const std::function<Result<std::optional<double>>(double seconds)>& frame) {
    // Or a script's Ctrl+C would write over the person's own clipboard.
    static std::string copied;
    copied.clear();
    ImGuiPlatformIO& system = ImGui::GetPlatformIO();
    system.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* words) { copied = words; };
    system.Platform_GetClipboardTextFn = [](ImGuiContext*) { return copied.c_str(); };

    Due due;
    double now = 0;  // seconds of the script's time
    double last = 0; // when a frame was last drawn

    auto draw = [&]() -> Result<Ok> {
        auto next = frame(now - last);
        if (!next.ok()) {
            return next.error();
        }

        last = now;
        due.drew(next.value());
        return Ok{};
    };

    // What's owed for what was just heard. It takes none of the script's time, so that wait alone
    // says how far a movement has got.
    auto settle = [&]() -> Result<Ok> {
        while (due.unsettled()) {
            auto drawn = draw();
            if (!drawn.ok()) {
                return drawn.error();
            }
        }
        return Ok{};
    };

    // A window draws as it opens.
    auto opened = settle();
    if (!opened.ok()) {
        return opened.error();
    }

    for (const Step& step : steps) {
        if (!step.inputs.empty()) {
            for (const Input& input : step.inputs) {
                hear(input);
                due.heard(input);
            }

            auto settled = settle();
            if (!settled.ok()) {
                return settled.error();
            }
        }

        double end = now + step.wait;
        while (now < end - sliver) {
            now = std::min(now + tick, end);
            auto rest = due.rest(now - last);
            if (!rest || *rest > sliver) {
                continue;
            }

            auto drawn = draw();
            if (!drawn.ok()) {
                return drawn.error();
            }
        }
    }

    return Ok{};
}

} // namespace orrery::ui
