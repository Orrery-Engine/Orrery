// Drawing with our own renderer through Dear ImGui: the pen that everything in the editor is drawn
// with, and the picture it draws in.
#pragma once

#include "asset/cache.h"
#include "core/error.h"
#include "core/picture.h"
#include "render/renderer.h"
#include "ui/look.h"
#include "window/window.h"

#include <imgui.h>

#include <memory>

namespace orrery::ui {

// A place on the screen, in the page's pixels. One of those is a pixel of the screen at 100%, and
// one and a half at 150%.
struct Box {
    float x = 0, y = 0, w = 0, h = 0;

    float right() const { return x + w; }
    float bottom() const { return y + h; }
    Box inset(float by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
};


// Where drawing goes, how many of the screen's pixels one of the page's is, and dark or light. What
// draws takes the page's pixels, and its edges land on whole pixels of the screen, as they do in a
// browser.
struct Pen {
    ImDrawList* list;
    float scale;
    const Look& look;

    // Whether edges may stand between two pixels, for something that's growing. Held to whole ones
    // it would shake on its way.
    bool loose = false;

    // The thickness of a one pixel line. A browser rounds a line down to whole pixels of the
    // screen, so it's still one of them at 150%.
    float hair() const;

    // The nearest whole pixel of the screen, or the very place when loose.
    float snap(float at) const;

    // A box's top left and bottom right corners, in pixels of the screen.
    ImVec2 low(const Box& box) const;
    ImVec2 high(const Box& box) const;

    // A filled box with round corners.
    void fill(const Box& box, float radius, ImU32 colour) const;
};


// Dear ImGui and the picture it's drawn in, which is a texture of the card's in RGBA8_UNORM. A
// program has one. The renderer and the cache have to outlive it.
//
// A frame is begin, whatever is drawn in the list that begin gives, and finish. Then show puts the
// picture in a window, and read brings it back, which needs no window.
class Drawing {
public:
    // Makes every pipeline it draws with. The errors are Shaders::find's, and notFound with path
    // gpu when the card can't make what drawing needs.
    static Result<std::unique_ptr<Drawing>> open(render::Renderer& renderer, Cache& cache);

    Drawing(const Drawing&) = delete;
    Drawing& operator=(const Drawing&) = delete;
    ~Drawing();

    // Hands a picture to the card, for ImDrawList::AddImage. The drawing keeps it for as long as it
    // lives. notFound with path gpu when the card can't take it.
    Result<ImTextureID> add(const Picture& picture);

    // Starts a frame of this size in pixels, this many seconds after the last.
    ImDrawList& begin(int width, int height, double seconds);

    // Draws the frame. Here and in the two below, a card that has gone is notFound with path gpu.
    Result<Ok> finish();

    // Puts the last frame in the window and waits as Renderer::show does. busy when the window has
    // no size.
    Result<Ok> show(window::Window& window);

    // The last frame, read back from the card.
    Result<Picture> read();

private:
    // NVRHI's types stay out of this header.
    struct Inside;

    explicit Drawing(std::unique_ptr<Inside> inside);

    std::unique_ptr<Inside> inside;
};

} // namespace orrery::ui
