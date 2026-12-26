// The bar that says Windows has animations turned off. Nothing on it eases, as it's only there while
// everything keeps still.
#include "ui/quiet.h"

#include "ui/controls/control.h"
#include "ui/look.h"
#include "ui/shadow.h"
#include "ui/text.h"

#include <algorithm>
#include <string>

namespace orrery::ui {

// The bar's height, a button's, and that of the line of words in both.
constexpr float bar = 32;
constexpr float button = 24;
constexpr float line = 18;

// The space from the bar's foot to the view's, which leaves room for the tools under it.
constexpr float under = 68;

// The space before the words, after them, at the sides of a button's own words, and round a button.
constexpr float before = 14;
constexpr float after = 12;
constexpr float beside = 10;
constexpr float gap = 4;

// In a narrow view the words have a line of their own over the buttons. The space over that line,
// and how much taller it makes the bar.
constexpr float over = 7;
constexpr float taller = 22;


std::optional<bool> quiet::draw(const Pen& pen, const Box& view, float window) {
    const std::string words = "Windows has animations turned off.";
    const std::string show = "Show movement";
    const std::string keep = "Keep still";

    float first = text::width(fineStrong, show) + 2 * beside;
    float second = text::width(fine, keep) + 2 * beside;
    float buttons = first + gap + second + gap;
    float said = before + text::width(fine, words) + after;

    bool narrow = said + buttons > view.w - 2 * look::gap;
    float width = narrow ? std::max(said, gap + buttons) : said + buttons;
    float height = narrow ? bar + taller : bar;

    float foot = std::min(view.bottom(), window - look::gap) - under;
    Box box{view.x + (view.w - width) / 2, foot - height, width, height};

    shadow::draw(pen, box, bar / 2, pen.look.floating);
    pen.fill(box, bar / 2, pen.look.raised);
    // The line on its edge falls inside it, and the fill has covered that.
    shadow::draw(pen, box, bar / 2, pen.look.floating.first(1));

    float down = narrow ? over : (bar - line) / 2;
    text::draw(pen, fine, box.x + before, box.y + down, line, pen.look.dim, words);

    // Against the right side, where they are when the words are beside them.
    Box yes{box.right() - buttons, foot - (bar + button) / 2, first, button};
    Box no{yes.right() + gap, yes.y, second, button};
    float top = yes.y + (button - line) / 2;
    std::optional<bool> chosen;

    if (control::press(pen, "show", yes)) {
        chosen = true;
    }
    pen.fill(yes, button / 2, ImGui::IsItemHovered() ? pen.look.thumb : pen.look.lit);
    text::draw(pen, fineStrong, yes.x + beside, top, line, pen.look.ink, show);

    if (control::press(pen, "keep", no)) {
        chosen = false;
    }
    bool lit = ImGui::IsItemHovered();
    if (lit) {
        pen.fill(no, button / 2, pen.look.lit);
    }
    text::draw(pen, fine, no.x + beside, top, line, lit ? pen.look.ink : pen.look.dim, keep);

    return chosen;
}

} // namespace orrery::ui
