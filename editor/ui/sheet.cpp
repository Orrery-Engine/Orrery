// Opens the sample, hears its keys and the wheel, and puts the parts in their places.
#include "ui/sheet.h"

#include "core/platform.h"
#include "ui/controls/picker.h"
#include "ui/light.h"
#include "ui/lists.h"
#include "ui/look.h"
#include "ui/motion.h"
#include "ui/popup.h"
#include "ui/quiet.h"
#include "ui/sample/parts.h"
#include "ui/sample/places.h"
#include "ui/sample/shapes.h"
#include "ui/shadow.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace orrery::ui {

// The picture, copied beside the program by CMake.
constexpr const char* file = "front-room.png";

// How far one notch of the wheel goes, which is what Chrome takes it for.
constexpr float notch = 100;

// The most seconds one frame moves the picture by. The time since the last one can be an hour when
// the window has been minimised, and the picture would jump.
constexpr double longest = 0.1;

// The height of the bar along the top, and of a pill in it with a line of its words. Then the space
// at the pill's sides, and between a key's name and what the key does.
constexpr float bar = 44;
constexpr float pill = 28;
constexpr float line = 18;
constexpr float beside = 10;
constexpr float after = 8;

// The space between two sentences in the bar.
constexpr float space = 4;

// The scrollbar's width, its least height, and the space round it.
constexpr float thin = 4;
constexpr float least = 32;
constexpr float round = 2;


Result<Sheet> sheet::open(Drawing& drawing) {
    // The program's own path, which the C runtime keeps.
    char* program = nullptr;
    _get_pgmptr(&program);

    std::ifstream stream(std::filesystem::path(program).parent_path() / file, std::ios::binary);
    if (!stream) {
        const char* detail = "The sample's picture, front-room.png, isn't beside the program. "
                             "Build orrery-editor again to put it back.";
        return Error{"notFound", file, detail, "", ""};
    }

    std::vector<uint8_t> bytes(std::istreambuf_iterator<char>(stream), {});
    auto picture = platform::decode(bytes);
    if (!picture.ok()) {
        return picture.error();
    }

    auto room = drawing.add(picture.value());
    if (!room.ok()) {
        return room.error();
    }

    return Sheet{.room = room.value(), .objects = sample::scatter()};
}


// Whether a button or a key went down in this frame.
static bool touched() {
    for (int button = 0; button < ImGuiMouseButton_COUNT; button++) {
        if (ImGui::IsMouseClicked(button)) {
            return true;
        }
    }

    for (int key = ImGuiKey_Keyboard_BEGIN; key < ImGuiKey_Keyboard_END; key++) {
        if (ImGui::IsKeyPressed(ImGuiKey(key), false)) {
            return true;
        }
    }

    return false;
}


// What this is, what was just chosen or else what there is to try now, and what Space does.
static void top(const Pen& pen, float y, float width, const Sheet& sheet) {
    std::string name = "Sample.";
    // The long way of saying it, and the short one for where that doesn't fit.
    std::string all = "Drag a number, or click it to type. Ctrl+K opens the command box.";
    std::string some = "Drag a number, or click it to type.";
    if (!sheet.said.empty()) {
        all = sheet.said;
        some = sheet.said;
    } else if (popup::shown(sample::commands)) {
        all = "This box doesn't run anything yet. Esc shuts it.";
        some = "Esc shuts this box.";
    }
    float then = look::side + text::width(strong, name) + space;

    std::string key = "Space";
    std::string starts = "moves the picture";
    std::string stops = "stops the picture";
    // As wide as the wider of the two, so that the pill keeps its size when Space is pressed.
    float words = std::max(text::width(fine, starts), text::width(fine, stops));
    float keyed = text::width(fine, key) + after;
    float wide = beside + keyed + after + words + beside;

    Box box{width - look::gap - wide, y + (bar - pill) / 2, wide, pill};
    // The words come first, and a narrow window has no room for the pill. With a popup open Space is
    // typed in it, so the pill would be wrong.
    float room = width - look::side - then;
    float left = box.x - look::side - then;
    bool pilled = !popup::shown() && text::width(body, some) <= left;
    const std::string& works = text::width(body, all) <= (pilled ? left : room) ? all : some;

    text::draw(pen, strong, look::side, y, bar, pen.look.ink, name);
    text::draw(pen, body, then, y, bar, pen.look.dim, text::fit(body, works, room));
    if (!pilled) {
        return;
    }

    pen.fill(box, pill / 2, pen.look.pill);
    shadow::draw(pen, box, pill / 2, pen.look.pillShadow);

    float middle = box.y + (pill - line) / 2;
    float start = box.right() - beside - words;
    text::draw(pen, fine, start, middle, line, pen.look.dim, sheet.moving ? stops : starts);
    sample::key(pen, start - after, middle, pen.look.rim, pen.look.dim, key);
}


// Shows how far down the window is, when there's more than it has room for. It starts under the
// bar, where it's clear of the pill.
static void scrollbar(const Pen& pen, float width, float height, float scroll, float whole) {
    float run = height - bar - 2 * round;
    if (whole <= height || run < least) {
        return;
    }

    float tall = std::max(least, run * height / whole);
    float down = (run - tall) * scroll / (whole - height);
    pen.fill({width - round - thin, bar + round + down, thin, tall}, thin / 2, pen.look.track);
}


std::optional<double> sheet::draw(const Pen& pen, float width, float height, Sheet& sheet) {
    const ImGuiIO& io = ImGui::GetIO();
    motion::begin(io.DeltaTime, !sheet.chosen.value_or(sheet.animated));
    typing::pace(sheet.blink);
    lists::begin();
    if (touched()) {
        sheet.said.clear();
    }

    // Moved ahead of the key, or the first frame would count the time it stood still.
    if (sheet.moving) {
        sheet.along += std::min(double(io.DeltaTime), longest);
    }
    bool writing = popup::shown() || typing::busy();
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false) && !writing) {
        sheet.moving = !sheet.moving;
    }

    // Not in the middle of a drag, which would be cut off with its control still under the pointer.
    bool dragging = io.MouseDown[ImGuiMouseButton_Left];
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_K) && !dragging) {
        if (popup::shown(sample::commands)) {
            popup::shut();
        } else {
            popup::open(sample::commands, {});
        }
    }

    auto places = sample::arrange(width, height);
    float furthest = std::max(0.0f, places.height - height);
    bool still = popup::shown() || lists::pointed();
    sheet.scroll = std::clamp(sheet.scroll - (still ? 0 : io.MouseWheel * notch), 0.0f, furthest);

    // The command box is placed by the room before it scrolls, as it stays put.
    Box room = places.room;
    for (Box* box : {&places.room, &places.inspector, &places.letters, &places.icons, &places.objects}) {
        box->y -= sheet.scroll;
    }

    pen.fill({0, 0, width, height}, 0, pen.look.backdrop);
    top(pen, -sheet.scroll, width, sheet);
    sample::room(pen, places.room, sheet.room, sheet.along);

    // Nothing behind a popup can be pointed at or pressed. It's asked once, as a button in here can
    // open one.
    bool behind = popup::shown();
    std::optional<std::string> chosen;

    auto others = [&] {
        sample::letters(pen, places.letters, places.room);
        sample::icons(pen, places.icons, places.room);
        ImGui::BeginDisabled(behind);
        chosen = sample::objects(pen, places.objects, places.room, sheet.objects);
        ImGui::EndDisabled();
    };

    // At a window's foot there's only a gap for the light under the room. In a window that scrolls
    // the backdrop goes on, and so does the light, but not over the column on the left.
    bool scrolls = furthest > 0;
    float foot = places.room.bottom();
    Box gap{0, foot, places.room.right() + look::gap, look::gap};
    Box open{places.room.x - look::gap, foot, width, look::reachUnder};

    // The light lies over the shadow of what's on the left of the room, and under any other's.
    bool listed = places.letters.right() < places.room.x;
    if (listed) {
        others();
    }
    light::spill(pen, places.room, scrolls ? open : gap, scrolls);
    if (!listed) {
        others();
    }

    ImGui::BeginDisabled(behind);
    if (!sheet.animated && !sheet.chosen) {
        sheet.chosen = quiet::draw(pen, places.room, height);
    }
    sample::inspector(pen, places.inspector, places.room, sheet.room, sheet.lamp, sheet.time);
    ImGui::EndDisabled();

    scrollbar(pen, width, height, sheet.scroll, places.height);

    // The popups come last, as they lie over all of the others.
    Box window{0, 0, width, height};
    if (auto change = picker::draw(pen, window, sheet.lamp.colour)) {
        sheet.lamp.colour = change->value;
        sheet.lamp.steps += change->first;
    }
    auto added = sample::components(pen, window, sheet.lamp, sheet.components);
    if (auto command = sample::command(pen, room, width, height, sheet.commands)) {
        chosen = command;
    }

    if (chosen) {
        sheet.said = "You chose " + *chosen + ". Nothing runs here yet.";
    } else if (added) {
        sheet.said = "You added " + *added + ". The sample has no panel for it yet.";
    }

    // Tab can come to a line or a list that's scrolled out of sight.
    auto field = typing::arrived() ? typing::arrived() : lists::arrived();
    if (field && !popup::shown()) {
        float under = field->bottom() / pen.scale + look::gap - height;
        float over = field->y / pen.scale - look::gap;
        sheet.scroll = std::clamp(sheet.scroll + std::max(under, 0.0f) + std::min(over, 0.0f), 0.0f, furthest);
    }

    bool moves = sheet.moving || motion::moving();
    return moves ? std::optional(0.0) : typing::rest();
}

} // namespace orrery::ui
