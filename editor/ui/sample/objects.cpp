// The panel of ten thousand objects. Its rows are .row in prototypes/editor/frame.css.
#include "ui/controls/control.h"
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/match.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <cstddef>
#include <numeric>

namespace orrery::ui {

// How many there are, and how many of them go by before one's a light.
constexpr int count = 10000;
constexpr int lights = 10;

// The height of the panel's header, and of the search field and a row.
constexpr float headerTall = 44;
constexpr float tall = 28;

// The height of a line of a row's name, and of the sentence for when nothing's found.
constexpr float line = 18;
constexpr float littleLine = 16;

// The space at a row's sides and between its icon and its name, and the icon's size.
constexpr float left = 8;
constexpr float right = 6;
constexpr float mark = 16;

// How much of an icon's grey shows.
constexpr float quiet = 0.75f;


// Whether the object of this number is a light, and otherwise it's a crate.
static bool shines(int number) { return number % lights == 0; }


// A number with a comma at the thousands, as far as ten thousand needs.
static std::string counted(int number) {
    std::string figures = std::to_string(number);
    if (figures.size() > 3) {
        figures.insert(figures.size() - 3, ",");
    }

    return figures;
}


// The numbers of all of them.
static std::vector<int> every() {
    std::vector<int> numbers(static_cast<size_t>(count));
    std::iota(numbers.begin(), numbers.end(), 0);

    return numbers;
}


sample::Objects sample::scatter() {
    Objects made;

    // Counted from 1, as somebody naming them would.
    for (int number = 1; number <= count; number++) {
        made.names.push_back((shines(number) ? "Light " : "Crate ") + counted(number));
        made.small.push_back(match::trimmed(made.names.back()));
    }

    made.found = every();
    return made;
}


std::optional<std::string> sample::objects(const Pen& pen, const Box& box, const Box& view, Objects& all) {
    constexpr const char* name = "objects";

    panel(pen, box, view);
    sample::header(pen, box, "Objects", counted(int(all.found.size())));

    // Asked ahead of the field, which lets go of the caret for an Enter.
    bool keys = typing::active(name);
    Box inner{box.x + look::gap, box.y + headerTall, box.w - 2 * look::gap, tall};
    std::string words = search::field(pen, name, inner, "Find an object", all.words);

    if (words != all.words) {
        std::string wanted = match::trimmed(words);
        all.words = words;
        all.found = wanted.empty() ? every() : match::holding(all.small, wanted);
        all.rows = {};
    }

    float top = inner.bottom() + look::gap;
    Box room{inner.x, top, inner.w, box.bottom() - look::gap - top};
    if (all.found.empty()) {
        std::string none = text::fit(fine, "No object has that name.", room.w - 2 * left);
        text::draw(pen, fine, room.x + left, room.y + left, littleLine, pen.look.faint, none);
    }

    auto row = [&](const lists::Row& each) {
        int number = all.found[size_t(each.number)];
        const char* picture = shines(number + 1) ? "lightbulb" : "cube";
        icon::draw(pen, picture, each.box.x + left, each.box.y + (tall - mark) / 2, mark, control::mix(0, pen.look.faint, quiet));

        float start = each.box.x + left + mark + look::gap;
        std::string fits = text::fit(body, all.names[size_t(number)], each.box.right() - right - start);
        text::draw(pen, body, start, each.box.y + (tall - line) / 2, line, pen.look.dim, fits);
    };

    lists::Rows rows{
        .count = int(all.found.size()),
        .tall = tall,
        .corner = look::tight,
        .light = pen.look.fill,
        .bar = pen.look.thumb,
    };
    auto chosen = lists::draw(pen, "objects list", room, rows, all.rows, keys, row);
    if (!chosen) {
        return std::nullopt;
    }

    // Enter takes the caret out of the field, and somebody going down the list wants it there
    // still.
    if (keys && !typing::active(name) && !ImGui::GetIO().MouseDown[ImGuiMouseButton_Left]) {
        typing::focus(ImGui::GetID(name), true);
    }
    return all.names[size_t(all.found[size_t(*chosen)])];
}

} // namespace orrery::ui
