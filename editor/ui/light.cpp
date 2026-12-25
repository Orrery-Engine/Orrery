// The light is read from the editor's own picture halfway through the frame, as the glass's is, and
// it stays on the card. Reading it back would cost a wait, or put it a frame behind.
#include "ui/light.h"

#include "render/shader.h"
#include "ui/card.h"
#include "ui/look.h"

#include <algorithm>
#include <cstdint>

namespace orrery::ui {

namespace {

// How many squares the view is shrunk into, which light.slang has too. A view of the page's shape
// is about as finely cut as the page's own table.
constexpr int across = 16;
constexpr int down = 9;

// How many times as fine it is after the first of the two steps, which light.slang has too.
constexpr int finer = 16;

// The squares hold linear light, and eight bits a colour would lose the dark end of it.
constexpr nvrhi::Format fine = nvrhi::Format::RGBA16_FLOAT;

// The page measures the room in the pixels of its picture, which is this wide, in this shape, and
// covers the view. A real level has no picture, so a view's distances are those of one that would
// just cover it.
constexpr float wide = 1600;
constexpr float shape = 16 / 9.0f;

// How far the light under the view goes on to the left, which is the width of the page's scene list.
constexpr float list = 256;

// How many corners a box has, and a triangle that covers a whole layer.
constexpr uint32_t square = 4;
constexpr uint32_t triangle = 3;


// light.slang's push constants.
struct Push {
    ImVec4 box, view;
    ImVec4 face, edge;
    ImVec2 reach;
    ImVec2 toward;
    float unit;
    float radius;
    float hair;
    float across;
    float caught, kept, spilt;
};

} // namespace


Result<card::Light> light::make(nvrhi::IDevice& device, render::Shaders& shaders, nvrhi::ISampler* sampler) {
    card::Recipe recipe{
        .file = "light.slang",
        .vertex = "whole",
        .pixel = "shrink",
        .bindings =
            {
                nvrhi::BindingLayoutItem::PushConstants(0, sizeof(Push)),
                nvrhi::BindingLayoutItem::Texture_SRV(0),
                nvrhi::BindingLayoutItem::Sampler(0),
            },
        .into = fine,
    };
    auto shrink = card::make(device, shaders, recipe);
    if (!shrink.ok()) {
        return shrink.error();
    }

    recipe.pixel = "gather";
    auto gather = card::make(device, shaders, recipe);
    if (!gather.ok()) {
        return gather.error();
    }

    recipe.vertex = "box";
    recipe.pixel = "face";
    recipe.blend = card::over();
    recipe.shape = nvrhi::PrimitiveType::TriangleStrip;
    recipe.into = card::format;
    auto face = card::make(device, shaders, recipe);
    if (!face.ok()) {
        return face.error();
    }

    recipe.pixel = "spill";
    auto spill = card::make(device, shaders, recipe);
    if (!spill.ok()) {
        return spill.error();
    }

    auto small = card::layer(device, across * finer, down * finer, fine, "light");
    auto squares = card::layer(device, across, down, fine, "light");
    if (!small || !squares) {
        return card::unmade();
    }

    card::Light light{shrink.value(), gather.value(), face.value(), spill.value(), sampler, *small, *squares};
    light.between = card::reads(device, light.gather, light.small, sampler, sizeof(Push));
    light.onFace = card::reads(device, light.face, light.squares, sampler, sizeof(Push));
    light.onBackdrop = card::reads(device, light.spill, light.squares, sampler, sizeof(Push));
    if (!light.between || !light.onFace || !light.onBackdrop) {
        return card::unmade();
    }

    return light;
}


bool light::fit(nvrhi::IDevice& device, card::Light& light, const card::Layer& picture) {
    light.behind = card::reads(device, light.shrink, picture, light.sampler, sizeof(Push));
    return light.behind != nullptr;
}


// What a box and the view come to on the card, but for the size of the picture.
static Push placed(const Pen& pen, const Box& box, const Box& view) {
    ImVec2 low = pen.low(box);
    ImVec2 high = pen.high(box);
    ImVec2 viewLow = pen.low(view);
    ImVec2 viewHigh = pen.high(view);

    return {
        .box = {low.x, low.y, high.x - low.x, high.y - low.y},
        .view = {viewLow.x, viewLow.y, viewHigh.x - viewLow.x, viewHigh.y - viewLow.y},
        .unit = std::max(view.w, view.h * shape) / wide * pen.scale,
        .radius = look::wide * pen.scale,
        .hair = pen.hair() * pen.scale,
        .spilt = pen.look.spilt,
    };
}


// Runs when the card's work is written down and the list has come to where the light is taken.
static void shrink(const ImDrawList*, const ImDrawCmd* command) {
    const card::Stage& stage = card::stage();
    const card::Light& light = stage.light;
    const void* push = command->UserCallbackData;

    auto all = [](const card::Layer& layer) { return card::view(layer, {0, layer.width, 0, layer.height}); };
    card::draw(stage.commands, light.shrink, light.behind, light.small, all(light.small), triangle, push, sizeof(Push));
    card::draw(stage.commands, light.gather, light.between, light.squares, all(light.squares), triangle, push, sizeof(Push));
}


// Draws a box that light falls on, with the pipeline for what it is and what that reads.
static void draw(const ImDrawCmd* command, const card::Made& made, nvrhi::IBindingSet* reads) {
    const card::Stage& stage = card::stage();
    Push push = *static_cast<const Push*>(command->UserCallbackData);
    push.reach = {2.0f / float(stage.picture.width), 2.0f / float(stage.picture.height)};

    auto part = card::view(stage.picture, card::clip(command->ClipRect, stage.picture));
    card::draw(stage.commands, made, reads, stage.picture, part, square, &push, sizeof(push));
}


static void face(const ImDrawList*, const ImDrawCmd* command) {
    const card::Light& light = card::stage().light;
    draw(command, light.face, light.onFace);
}


static void spill(const ImDrawList*, const ImDrawCmd* command) {
    const card::Light& light = card::stage().light;
    draw(command, light.spill, light.onBackdrop);
}


void light::take(const Pen& pen, const Box& view) {
    Push push = placed(pen, view, view);
    pen.list->AddCallback(shrink, &push, sizeof(push));
}


void light::spill(const Pen& pen, const Box& view) {
    float gap = look::gap;
    float under = view.w + list + 2 * gap;

    // The two at the sides run in behind the view as far as its round corners.
    struct Strip {
        Box box;
        ImVec2 toward;
    };
    const Strip strips[] = {
        {{view.x - gap, view.y, gap + look::wide, view.h}, {1, 0}},
        {{view.right() - look::wide, view.y, gap + look::wide, view.h}, {-1, 0}},
        {{view.right() + gap - under, view.bottom(), under, gap}, {0, -1}},
    };

    for (const Strip& strip : strips) {
        Push push = placed(pen, strip.box, view);
        push.toward = strip.toward;
        pen.list->AddCallback(ui::spill, &push, sizeof(push));
    }
}


void light::face(const Pen& pen, const Box& box, const Box& view) {
    Push push = placed(pen, box, view);
    push.face = ImGui::ColorConvertU32ToFloat4(pen.look.panel);
    push.edge = ImGui::ColorConvertU32ToFloat4(pen.look.edge);
    push.caught = pen.look.caught;
    push.kept = pen.look.kept;
    push.across = look::reach * pen.scale;

    if (box.right() <= view.x) {
        push.toward = {1, 0};
    } else if (box.x >= view.right()) {
        push.toward = {-1, 0};
    } else {
        push.toward = {0, -1};
        push.across = look::reachUnder * pen.scale;
    }

    pen.list->AddCallback(ui::face, &push, sizeof(push));
}

} // namespace orrery::ui
