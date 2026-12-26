// Draws a world: each mesh lit by the suns with traced shadows, or its colour or normal alone.
#pragma once

#include "asset/cache.h"
#include "asset/models.h"
#include "core/error.h"
#include "core/id.h"
#include "core/picture.h"
#include "render/device.h"
#include "window/window.h"
#include "world/overlay.h"
#include "world/view.h"
#include "world/world.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace orrery::render {

// A graphics card as Windows lists it. memory is the video memory of its own, in bytes.
struct Gpu {
    std::string name;
    uint64_t memory = 0;
    bool traces = false, software = false;
};


// Every card here, the software one included.
std::vector<Gpu> gpus();


// What a picture shows. light is the light of the suns alone. lit is the same, except that a level
// with no sun shows its flat colours, until lamps light it.
enum class Layer { lit, light, colour, normal };

// An eye's buffers, with NVRHI's types, which stay out of this header.
struct Buffers;


// One view's buffers, at one size. It has to go before the renderer that made it.
class Eye {
public:
    ~Eye();

private:
    friend class Renderer;
    friend nvrhi::ITexture* picture(Eye& eye);

    explicit Eye(std::unique_ptr<Buffers> buffers);

    std::unique_ptr<Buffers> buffers;
};


// A driver update, or a laptop changing cards, can take the card away while a program runs. From
// then on draw, read, ids, capture, show and reload give notFound with path gpu, saying so, eye
// gives null, and refresh and changed do nothing. The program has to be started again. begin and
// present in device.h say the same.
class Renderer {
public:
    // Opens the card with the most memory that traces rays. With software set, or
    // ORRERY_SOFTWARE=1, Windows' software renderer counts too. notFound with path gpu when none
    // will do or it can't use a shader, and with path debug when ORRERY_GRAPHICS_DEBUG=1 and
    // there's no debug layer. invalid with a shader's file in path when no pipeline can be made of
    // it.
    //
    // Every pipeline is made here, from the shaders in the folder ORRERY_SHADERS names, or else in
    // shaders beside the program. A shader that's missing or doesn't compile gives Shaders::find's
    // error. What's compiled is kept in the cache. The cache and the models have to outlive the
    // renderer.
    static Result<std::unique_ptr<Renderer>> open(Models& models, // asked at each refresh
                                                  Cache& cache, bool software = false);
    ~Renderer();

    const Gpu& gpu() const;

    // Reads every object with a mesh or a sun out of the world. A model that's still importing
    // draws nothing, and is asked for again at the next refresh or changed. One that won't import
    // draws as a magenta box a metre each way, scaled and turned as the object is.
    void refresh(const World& world);

    // Reads these objects again, and everything under them, and no others. A deleted object's
    // children can't be found from it, so pass every ID that went, as Commands::apply gives them in
    // touched. It asks for each model in use, even when no object is given.
    void changed(const World& world, std::span<const Id> objects);

    // Buffers to draw a view into, blank until drawn. Null when the card can't make them or a side
    // is under 16 or over 8,192.
    std::unique_ptr<Eye> eye(int width, int height);

    // Draws what was last refreshed into the eye, with one layer of it as the picture and the
    // overlay on top. The overlay's outlines aren't drawn yet.
    Result<Ok> draw(Eye& eye, const View& view, const Overlay& overlay = {}, // drawn on top
                    Layer layer = Layer::lit);

    // The eye's picture, read back from the card.
    Result<Picture> read(Eye& eye);

    // The object at each pixel of what was last drawn, row by row from the top, with an empty ID
    // where there's none.
    Result<std::vector<Id>> ids(Eye& eye);

    // A fresh eye, drawn and read. range for a side under 16 or over 8,192, and notFound with path
    // gpu when the card can't make it.
    Result<Picture> capture(const View& view, int width, int height, Layer layer = Layer::lit);

    // Puts the eye's picture in the window, and holds a loop to about the rate of the screen the
    // window is on, whether or not anybody can see it. Where the graphics driver has vertical sync
    // off, a timer does the holding, and a frame can now and then be shown twice or not at all. The
    // picture isn't stretched: what fits is shown from the top left, and the rest of the window is
    // the background. A window of no size is shown nothing and gives Ok at once, so a loop should
    // wait on its window while it's minimised, or it'll spin.
    Result<Ok> show(window::Window& window, Eye& eye);

    // The models that wouldn't import or came in with something left out, as Models::faults has
    // them.
    std::vector<Error> faults() const;

    // Makes again the pipelines whose shaders have changed on disk, and gives back whether any had.
    // One that fails keeps drawing as it was and its error comes back, with every failure's words
    // in detail, and it isn't tried again until its file changes. It compiles, so call it between
    // frames, on the thread that draws.
    Result<bool> reload();

private:
    friend nvrhi::IDevice& device(Renderer& renderer);
    friend Result<Frame> begin(Renderer& renderer, window::Window& window);
    friend Result<Ok> present(Renderer& renderer, window::Window& window);

    // NVRHI's types stay out of this header.
    struct Inside;

    explicit Renderer(std::unique_ptr<Inside> inside);

    std::unique_ptr<Inside> inside;
};

} // namespace orrery::render
