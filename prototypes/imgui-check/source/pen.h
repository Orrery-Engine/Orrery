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
    // Edges may stand between two pixels, for something that's growing. Held to whole ones it would shake on its way.
    bool loose = false;

    // A one pixel border. A browser rounds a border down to whole pixels of the screen, so it stays one pixel thin at 150%.
    float hair() const { return std::max(1.0f, std::floor(scale)) / scale; }
    // Half a pixel goes up. A third of a pixel added on can leave a half just short of one, so a little is allowed for that.
    float snap(float at) const { return loose ? at * scale : std::floor(at * scale + 0.5f + 1 / 64.0f); }
    ImVec2 low(const Box& box) const { return {snap(box.x), snap(box.y)}; }
    ImVec2 high(const Box& box) const { return {snap(box.right()), snap(box.bottom())}; }

    // Dear ImGui's own rounded rectangle.
    void fill(const Box& box, float radius, ImU32 colour) const { list->AddRectFilled(low(box), high(box), colour, radius * scale); }

    // These change what's already in the list, from the corner `first` on: how strongly it shows, and its size around a point.
    int mark() const { return list->VtxBuffer.Size; }
    void fade(int first, float by) const {
        for (int index = first; index < list->VtxBuffer.Size; index++) {
            auto& colour = list->VtxBuffer[index].col;
            colour = (colour & ~IM_COL32_A_MASK) | ImU32((colour >> IM_COL32_A_SHIFT) * by + 0.5f) << IM_COL32_A_SHIFT;
        }
    }
    void grow(int first, ImVec2 around, float by) const {
        for (int index = first; index < list->VtxBuffer.Size; index++) {
            auto& corner = list->VtxBuffer[index].pos;
            corner = {around.x * scale + (corner.x - around.x * scale) * by, around.y * scale + (corner.y - around.y * scale) * by};
        }
    }
};
