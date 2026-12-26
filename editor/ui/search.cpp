// The field's look is .field in prototypes/editor/look.css.
#include "ui/search.h"

#include "ui/controls/control.h"
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/motion.h"
#include "ui/popup.h"
#include "ui/text.h"
#include "ui/typing.h"

namespace orrery::ui {

// The space at the field's sides, its icon's size, the space after that, and the height of a line.
constexpr float side = 8;
constexpr float mark = 16;
constexpr float after = 6;
constexpr float line = 18;


std::string search::field(const Pen& pen, const char* name, const Box& box, const char* hint, const std::string& words) {
    float brightness = motion::ease(ImGui::GetID((std::string(name) + " lit").c_str()), control::pointed(pen, box), look::fade);
    pen.fill(box, look::round, control::mix(pen.look.fill, pen.look.lit, brightness));
    icon::draw(pen, "magnifying-glass", box.x + side, box.y + (box.h - mark) / 2, mark, pen.look.faint);

    float start = box.x + side + mark + after;
    typing::Slot slot{
        .box = box,
        .room = {start, box.y + (box.h - line) / 2, box.right() - side - start, line},
        .style = body,
        .colour = pen.look.ink,
    };

    // Asked ahead of the line, which lets go of the caret for an Escape.
    bool emptied = typing::active(name) && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    std::string written = typing::line(pen, name, slot, words).words;

    if (written.empty()) {
        text::draw(pen, body, start, slot.room.y, line, pen.look.faint, hint);
    }
    if (typing::open(name)) {
        control::ring(pen, box);
    }

    return emptied ? "" : written;
}


void search::refresh(Search& search, const char* name) {
    bool open = popup::shown(name);
    if (open && !search.open) {
        search = {};
    }

    search.open = open;
}


void search::take(Search& search, const std::string& words) {
    if (words != search.words) {
        search.words = words;
        search.rows = {};
    }
}

} // namespace orrery::ui
