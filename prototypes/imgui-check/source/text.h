#pragma once
// Text in the look's sizes and weights, placed the way a line of CSS text is.
#include "pen.h"
#include <string>

// Three ways to draw it, so they can be looked at side by side.
// plain: Dear ImGui as it comes, with stb_truetype and the installed Segoe UI files.
// loader: Dear ImGui's own text drawing, with the letters drawn by DirectWrite.
// shaped: the same letters, kerned and placed to a quarter of a pixel by us.
enum class Way { plain, loader, shaped };

// look.css calls `fine` small, which is a macro in the Windows headers.
enum Style { fine, fineStrong, fineBold, symbol, body, strong, typed, title };

namespace text {
    // Called again when the scale changes, or `heavy`, the weight of the strong styles, which is higher in light mode.
    void load(Way way, float scale, int heavy);
    // In the page's pixels.
    float width(Style style, const std::string& words);
    // How far the letter at byte `index` starts from the first one, and the nearest place between two letters to `x`, as a byte.
    float until(Style style, const std::string& words, int index);
    int at(Style style, const std::string& words, float x);
    // From the top of the tallest letter to the foot of the lowest.
    float tall(Style style);
    // `line` is the line height, and `y` the top of the line.
    void draw(const Pen& pen, Style style, float x, float y, float line, ImU32 colour, const std::string& words);
}
