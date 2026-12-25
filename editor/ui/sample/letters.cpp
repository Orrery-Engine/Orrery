// A row for each style, with three words in the three greys.
#include "ui/look.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"
#include "ui/text.h"

namespace orrery::ui {

// From the panel's top to its first row, the height of a row, and the width of the column that
// names the styles, which is the inspector's.
constexpr float start = 44;
constexpr float row = 36;
constexpr float names = 84;


// A style, and what the panel calls it.
struct Sample {
    Style style;
    const char* name;
};

constexpr Sample samples[] = {
    {title, "17 strong"},     {typed, "17"},            {strong, "13 strong"}, {body, "13"},
    {fineBold, "12 bold"},    {fineStrong, "12 strong"}, {fine, "12"},
};


void sample::letters(const Pen& pen, const Box& box) {
    panel(pen, box);
    header(pen, box, "Letters", "three sizes, three greys");

    float left = box.x + look::side;
    float third = (box.w - 2 * look::side - names) / 3;
    float top = box.y + start;

    for (const Sample& sample : samples) {
        float word = left + names;
        text::draw(pen, fine, left, top, row, pen.look.dim, sample.name);
        text::draw(pen, sample.style, word, top, row, pen.look.ink, "Lamp");
        text::draw(pen, sample.style, word + third, top, row, pen.look.dim, "Crate");
        text::draw(pen, sample.style, word + 2 * third, top, row, pen.look.faint, "Door");
        top += row;
    }
}

} // namespace orrery::ui
