// What the files in this folder share when they draw on the card: making a pipeline, and what a
// callback of ours in Dear ImGui's list draws with. NVRHI's types are in it, so it's for the .cpp
// files here and a panel never includes it.
#pragma once

#include "core/error.h"

#include <imgui.h>
#include <nvrhi/nvrhi.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace orrery::render {
class Shaders;
}

namespace orrery::ui::card {

// The picture's format and the window's. It isn't an sRGB one, so colours are mixed as they're
// written. With an sRGB one the weight of every letter changes.
inline constexpr nvrhi::Format format = nvrhi::Format::RGBA8_UNORM;


// What's said when the card can't make something that drawing needs.
Error unmade();


// A pipeline and the layout of what it reads.
struct Made {
    nvrhi::BindingLayoutHandle layout;
    nvrhi::GraphicsPipelineHandle pipeline;
};


// What a pipeline is made from: two entry points of a file in shaders, and how they're used.
struct Recipe {
    const char* file;
    const char* vertex;
    const char* pixel;
    std::vector<nvrhi::VertexAttributeDesc> corner; // none when the shader makes up its own
    std::vector<nvrhi::BindingLayoutItem> bindings;
    nvrhi::BlendState::RenderTarget blend; // or else it writes over what's there
    nvrhi::PrimitiveType shape = nvrhi::PrimitiveType::TriangleList;
    nvrhi::Format into = format;
};

// render::Pipelines makes them too, and can't blend.
Result<Made> make(nvrhi::IDevice& device, render::Shaders& shaders, const Recipe& recipe);


// Lays what's drawn over what's there. The picture itself stays solid.
nvrhi::BlendState::RenderTarget over();


// A picture that can be drawn into and then read.
struct Layer {
    int width = 0, height = 0;
    nvrhi::TextureHandle texture;
    nvrhi::FramebufferHandle frame;
};

// Nothing when the card can't make it.
std::optional<Layer> layer(nvrhi::IDevice& device, int width, int height, nvrhi::Format kind, const char* name);


// What shadows are drawn with.
struct Shade {
    Made made;
    nvrhi::BindingSetHandle reads;
};


// What glass is drawn with. The picture behind it goes into the first small one, across into the
// second and down into the first again, and the sheet shows that.
struct Frost {
    Made shrink, blur, sheet;
    nvrhi::SamplerHandle sampler;

    // Made for a picture's size by glass::fit.
    Layer small[2];
    nvrhi::BindingSetHandle behind, across, down, done;
};


// What the view's light on the frame is drawn with. The view is shrunk into the small one and that
// is gathered into the squares, which the faces and the backdrop read.
struct Light {
    Made shrink, gather, face, spill;
    nvrhi::SamplerHandle sampler;
    Layer small, squares;
    nvrhi::BindingSetHandle between;
    nvrhi::BindingSetHandle onFace, onBackdrop; // the squares, as each of the two pipelines reads them

    // Made for a picture by light::fit.
    nvrhi::BindingSetHandle behind;
};


// What a callback in Dear ImGui's list has to draw with, while a frame's work is written down.
struct Stage {
    nvrhi::ICommandList& commands;
    const Layer& picture;
    const Shade& shade;
    const Frost& frost;
    const Light& light;
};

// The one in use. Only a callback may ask.
const Stage& stage();


// What a pipeline reads when that's some push constants of this many bytes, a layer and a sampler.
// Nothing when the card can't make it.
nvrhi::BindingSetHandle reads(nvrhi::IDevice& device, const Made& made, const Layer& layer, nvrhi::ISampler* sampler, size_t bytes);


// The part of a picture that a command of Dear ImGui's may draw in.
nvrhi::Rect clip(const ImVec4& box, const Layer& picture);


// The whole of a layer to draw over, with only this part of it touched.
nvrhi::ViewportState view(const Layer& layer, const nvrhi::Rect& part);


// Draws this many corners, which the vertex shader makes up, with some push constants. Nothing
// happens when no part of the view may be touched.
void draw(nvrhi::ICommandList& commands, const Made& made, nvrhi::IBindingSet* reads, const Layer& into, const nvrhi::ViewportState& view,
          uint32_t corners, const void* push, size_t bytes);

} // namespace orrery::ui::card


namespace orrery::ui::shadow {

// Makes the pipeline that shadows are drawn with.
Result<card::Shade> make(nvrhi::IDevice& device, render::Shaders& shaders);

} // namespace orrery::ui::shadow


namespace orrery::ui::glass {

// Makes the pipelines that glass is drawn with.
Result<card::Frost> make(nvrhi::IDevice& device, render::Shaders& shaders, nvrhi::ISampler* sampler);


// Makes the small pictures for a picture this size. Gives back whether the card could.
bool fit(nvrhi::IDevice& device, card::Frost& frost, const card::Layer& picture);

} // namespace orrery::ui::glass


namespace orrery::ui::light {

// Makes the pipelines that the view's light is drawn with, and the squares.
Result<card::Light> make(nvrhi::IDevice& device, render::Shaders& shaders, nvrhi::ISampler* sampler);


// Reads the light from this picture from now on. Gives back whether the card could.
bool fit(nvrhi::IDevice& device, card::Light& light, const card::Layer& picture);

} // namespace orrery::ui::light
