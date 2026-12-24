#pragma once
// Where drawing goes, in which colours, and how large the page's pixels are on this screen. Every drawing function takes the page's
// pixels and lands its edges on whole pixels of the screen, as a browser does.
#include <algorithm>
#include <cmath>
#include <imgui.h>

struct Box {
    float x, y, w, h;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    Box inset(float by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
};

struct Look;

struct Pen {
    ImDrawList* list;
    float scale;
    // Dark or light, from look.h.
    const Look& look;

    // A one pixel border. A browser rounds a border down to whole pixels of the screen, so it stays one pixel thin at 150%.
    float hair() const { return std::max(1.0f, std::floor(scale)) / scale; }
    // Half a pixel goes up. A third of a pixel added on can leave a half just short of one, so a little is allowed for that.
    float snap(float at) const { return std::floor(at * scale + 0.5f + 1 / 64.0f); }
    ImVec2 low(const Box& box) const { return {snap(box.x), snap(box.y)}; }
    ImVec2 high(const Box& box) const { return {snap(box.right()), snap(box.bottom())}; }

    // Dear ImGui's own rounded rectangle.
    void fill(const Box& box, float radius, ImU32 colour) const { list->AddRectFilled(low(box), high(box), colour, radius * scale); }
};
