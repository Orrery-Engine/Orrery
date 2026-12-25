// Reading a script into inputs, and playing them.
#include "ui/script.h"

#include "core/platform.h"
#include "ui/due.h"
#include "ui/input.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>

namespace orrery::ui {

using script::Step;
using window::Input;

// The longest one wait, in milliseconds. It's ten minutes, so that a slip of a few noughts is
// refused and doesn't look like a hang.
constexpr double longestWait = 600000;

// Seconds between the frames of a wait, which is 60 a second.
constexpr double tick = 1 / 60.0;

// Seconds too few to be a tick of their own, left over from adding ticks up.
constexpr double sliver = 1e-9;

// The space round a step. A file from Windows ends its lines with \r\n.
constexpr std::string_view blank = " \t\r";

// What some editors on Windows put ahead of a file's first character.
constexpr std::string_view mark = "\xEF\xBB\xBF";


// Where the script has left the pointer and the keys that go with others.
struct Hands {
    double x = 0, y = 0; // in the window's pixels
    bool ctrl = false, shift = false, alt = false;
};


static std::string_view trimmed(std::string_view text) {
    auto first = text.find_first_not_of(blank);
    if (first == std::string_view::npos) {
        return {};
    }

    auto last = text.find_last_not_of(blank);
    return text.substr(first, last - first + 1);
}


// The words of a step, parted by spaces.
static std::vector<std::string_view> split(std::string_view text) {
    std::vector<std::string_view> words;

    while (!(text = trimmed(text)).empty()) {
        auto end = std::min(text.find_first_of(blank), text.size());
        words.push_back(text.substr(0, end));
        text.remove_prefix(end);
    }

    return words;
}


// A whole word as a number. Nothing for anything else, infinity and nan included.
static std::optional<double> number(std::string_view word) {
    double value = 0;
    const char* end = word.data() + word.size();
    auto read = std::from_chars(word.data(), end, value);

    if (read.ec != std::errc() || read.ptr != end || !std::isfinite(value)) {
        return std::nullopt;
    }

    return value;
}


// An input of this kind, where the pointer is and with what's held.
static Input made(Input::Kind kind, const Hands& hands) {
    Input input{kind};
    input.x = hands.x;
    input.y = hands.y;
    input.ctrl = hands.ctrl;
    input.shift = hands.shift;
    input.alt = hands.alt;

    return input;
}


// The name window::Input has for a key, or nothing when there's no such key.
static std::optional<std::string> named(std::string_view word) {
    if (word == "Enter") {
        return "Return";
    }
    if (word == "Ctrl" || word == "Shift" || word == "Alt") {
        return "Left " + std::string(word);
    }
    if (input::key(word) == ImGuiKey_None) {
        return std::nullopt;
    }

    return std::string(word);
}


// A key going down or coming up, as a window hears it. Ctrl, Shift and Alt change what's held first,
// so their own inputs say so too.
static Input stroke(const std::string& name, bool down, Hands& hands) {
    if (name.ends_with(" Ctrl")) {
        hands.ctrl = down;
    }
    if (name.ends_with(" Shift")) {
        hands.shift = down;
    }
    if (name.ends_with(" Alt")) {
        hands.alt = down;
    }

    Input input = made(Input::Kind::key, hands);
    input.name = name;
    input.down = down;

    return input;
}


// Adds a press and release of a key such as Shift+Home, with what comes before it. False when
// there's no such key.
static bool tap(std::string_view word, Hands& hands, std::vector<Input>& inputs) {
    std::vector<std::string> pressed;

    for (auto [prefix, name, held] : {std::tuple{"Ctrl+", "Left Ctrl", hands.ctrl},
                                      std::tuple{"Shift+", "Left Shift", hands.shift},
                                      std::tuple{"Alt+", "Left Alt", hands.alt}}) {
        if (!word.starts_with(prefix)) {
            continue;
        }
        word.remove_prefix(std::string_view(prefix).size());

        // One that a hold step has down already isn't pressed again, or it would be let go here.
        if (!held) {
            pressed.push_back(name);
        }
    }

    auto key = named(word);
    if (!key) {
        return false;
    }
    pressed.push_back(*key);

    for (const auto& name : pressed) {
        inputs.push_back(stroke(name, true, hands));
    }
    for (auto name = pressed.rbegin(); name != pressed.rend(); name++) {
        inputs.push_back(stroke(*name, false, hands));
    }

    return true;
}


// What typing these words at once sends. A word is typed when it's a number or one character, and
// is otherwise a key. Gives back the first that's neither.
static std::optional<std::string_view> rush(
    std::string_view words,
    Hands& hands,
    std::vector<Input>& inputs
) {
    for (auto word : split(words)) {
        // The bytes of UTF-8 that start a character are all but those from 0x80 to 0xBF.
        auto characters = std::ranges::count_if(word, [](char byte) {
            return (static_cast<unsigned char>(byte) & 0xC0) != 0x80;
        });

        if (characters == 1 || number(word)) {
            Input text = made(Input::Kind::text, hands);
            text.name = word;
            inputs.push_back(text);
        } else if (!tap(word, hands, inputs)) {
            return word;
        }
    }

    return std::nullopt;
}


// Reads one step, which has no space round it. The error is a sentence about what's wrong with it,
// for read to put the line in front of.
static Result<Step> parse(
    std::string_view text,
    float scale,
    const std::filesystem::path& folder,
    Hands& hands
) {
    auto refused = [](std::string why) { return Error{"invalid", "", std::move(why), "", ""}; };

    auto space = std::min(text.find_first_of(blank), text.size());
    std::string_view verb = text.substr(0, space);
    std::string_view rest = trimmed(text.substr(space));
    std::vector<std::string_view> words = split(rest);
    Step step;

    if (verb == "point") {
        auto x = words.size() == 2 ? number(words[0]) : std::nullopt;
        auto y = words.size() == 2 ? number(words[1]) : std::nullopt;
        if (!x || !y) {
            return refused("point takes two numbers, such as point 1700 187.");
        }

        hands.x = *x * scale;
        hands.y = *y * scale;
        step.inputs.push_back(made(Input::Kind::pointer, hands));
    } else if (verb == "press" || verb == "release") {
        int button = rest.empty() || rest == "left" ? 1 : rest == "middle" ? 2
                     : rest == "right"              ? 3
                                                    : 0;
        if (!button) {
            return refused(std::string(verb) + " takes nothing, middle or right.");
        }

        Input input = made(Input::Kind::button, hands);
        input.button = button;
        input.down = verb == "press";
        input.clicks = 1;
        step.inputs.push_back(input);
    } else if (verb == "wheel") {
        auto notches = words.size() == 1 ? number(words[0]) : std::nullopt;
        if (!notches) {
            return refused("wheel takes a number of notches, such as wheel -1.");
        }

        Input input = made(Input::Kind::wheel, hands);
        input.notches = *notches;
        step.inputs.push_back(input);
    } else if (verb == "hold" || verb == "let") {
        auto key = named(rest);
        if (!key) {
            return refused(std::string(verb) + " takes the name of a key, such as " +
                           std::string(verb) + " Alt.");
        }

        step.inputs.push_back(stroke(*key, verb == "hold", hands));
    } else if (verb == "key") {
        if (!tap(rest, hands, step.inputs)) {
            return refused("key takes the name of a key, such as Escape, K or Shift+Home.");
        }
    } else if (verb == "type") {
        if (rest.empty()) {
            return refused("type takes the text to type, such as type 12.5.");
        }

        Input input = made(Input::Kind::text, hands);
        input.name = rest;
        step.inputs.push_back(input);
    } else if (verb == "rush") {
        if (words.empty()) {
            return refused("rush takes keys and text, such as rush 7 Tab 8 Enter.");
        }
        if (auto unknown = rush(rest, hands, step.inputs)) {
            return refused("there's no key called " + std::string(*unknown) + ".");
        }
    } else if (verb == "wait") {
        auto time = words.size() == 1 ? number(words[0]) : std::nullopt;
        if (!time || *time < 0 || *time > longestWait) {
            return refused("wait takes milliseconds from 0 to 600000, such as wait 80.");
        }

        step.wait = *time / 1000;
    } else if (verb == "drop") {
        if (rest.empty()) {
            return refused("drop takes a file, such as drop models/box.glb.");
        }

        std::filesystem::path file = std::u8string(rest.begin(), rest.end());
        Input input = made(Input::Kind::drop, hands);
        input.name = platform::spell((folder / file).lexically_normal());
        step.inputs.push_back(input);
    } else if (verb == "settle" || verb == "await") {
        return refused(std::string(verb) + " waits for a hub, and this editor doesn't open one yet.");
    } else {
        return refused("there's no step called " + std::string(verb) +
                       ". The steps are point, press, release, wheel, hold, let, key, type, rush, "
                       "wait and drop.");
    }

    return step;
}


Result<std::vector<Step>> script::read(
    std::string_view text,
    float scale,
    const std::filesystem::path& folder
) {
    if (text.starts_with(mark)) {
        text.remove_prefix(mark.size());
    }

    std::vector<Step> steps;
    Hands hands;
    int line = 1;
    bool typing = false; // whether the step before this one, on this line, was type

    for (size_t start = 0; start <= text.size();) {
        size_t end = std::min(text.find_first_of(",\n", start), text.size());
        std::string_view each = trimmed(text.substr(start, end - start));

        if (!each.empty()) {
            auto step = parse(each, scale, folder, hands);
            if (!step.ok()) {
                Error error = step.error();
                error.path = "line " + std::to_string(line);
                error.got = each;
                error.detail = "Line " + std::to_string(line) + " of the script, \"" + error.got +
                               "\": " + error.detail;

                // What follows type after a comma was most likely meant to be typed.
                if (typing) {
                    error.detail += " A comma ends a step, inside type too.";
                }
                return error;
            }

            steps.push_back(std::move(step.value()));
        }

        typing = each.starts_with("type ");
        if (end < text.size() && text[end] == '\n') {
            line++;
            typing = false;
        }
        start = end + 1;
    }

    return steps;
}


Result<Ok> script::play(
    std::span<const Step> steps,
    const std::function<void(const Input&)>& hear,
    const std::function<Result<bool>(double seconds)>& frame
) {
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
        auto moving = frame(now - last);
        if (!moving.ok()) {
            return moving.error();
        }

        last = now;
        due.drew(moving.value());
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
            }
            due.heard();

            auto settled = settle();
            if (!settled.ok()) {
                return settled.error();
            }
        }

        double end = now + step.wait;
        while (now < end - sliver) {
            now = std::min(now + tick, end);
            if (!due.owed()) {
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
