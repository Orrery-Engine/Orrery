// The glass reads the editor's own picture where it lies, halfway through the frame. It's shrunk
// into a small picture first, as a blur this wide costs a lot at full size and leaves nothing finer
// to see. Every sheet in a frame uses the same two small pictures, one sheet after another.
#include "ui/glass.h"

#include "render/shader.h"
#include "ui/card.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace orrery::ui {

namespace {

// How many of the picture's pixels go into one of the small picture, each way. Shrinking 32 times
// left corners in the curves.
constexpr int shrunk = 8;

// The small pictures' format. With eight bits a colour the steps from one level to the next come
// out as squares, since the glass more than doubles every difference.
constexpr nvrhi::Format fine = nvrhi::Format::RGBA16_FLOAT;

// How much shrinking and enlarging blur by themselves, as a variance in the small picture's pixels:
// a twelfth for the one and a sixth for the other. The blur leaves that much out.
constexpr float already = 1 / 4.0f;

// The least variance that's still blurred by, as none at all would divide by nothing.
constexpr float least = 0.1f;

// How many corners a box has, and a triangle that covers a whole view.
constexpr uint32_t square = 4;
constexpr uint32_t triangle = 3;


// glass.slang's push constants.
struct Push {
    ImVec4 box, seen, tint;
    ImVec2 reach;
    ImVec2 from, used, pixel;
    ImVec2 pace;
    float sigma;
    float radius;
    float rich, glow;
};


// A sheet as its callback gets it, in the picture's pixels.
struct Placed {
    ImVec2 low, high;
    float radius;
    float sigma; // the blur's standard deviation
    Glass glass;
};

} // namespace


Result<card::Frost> glass::make(
    nvrhi::IDevice& device,
    render::Shaders& shaders,
    nvrhi::ISampler* sampler
) {
    card::Recipe recipe{
        .file = "glass.slang",
        .vertex = "whole",
        .pixel = "shrink",
        .bindings = {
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

    recipe.pixel = "blur";
    auto blur = card::make(device, shaders, recipe);
    if (!blur.ok()) {
        return blur.error();
    }

    recipe.vertex = "sheet";
    recipe.pixel = "shown";
    recipe.blend = card::over();
    recipe.shape = nvrhi::PrimitiveType::TriangleStrip;
    recipe.into = card::format;
    auto sheet = card::make(device, shaders, recipe);
    if (!sheet.ok()) {
        return sheet.error();
    }

    card::Frost frost;
    frost.shrink = shrink.value();
    frost.blur = blur.value();
    frost.sheet = sheet.value();
    frost.sampler = sampler;
    return frost;
}


bool glass::fit(nvrhi::IDevice& device, card::Frost& frost, const card::Layer& picture) {
    int width = (picture.width + shrunk - 1) / shrunk;
    int height = (picture.height + shrunk - 1) / shrunk;

    for (auto& each : frost.small) {
        auto made = card::layer(device, width, height, fine, "glass");
        if (!made) {
            return false;
        }
        each = *made;
    }

    auto reads = [&](const card::Made& made, const card::Layer& layer) {
        auto items = nvrhi::BindingSetDesc()
                         .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(Push)))
                         .addItem(nvrhi::BindingSetItem::Texture_SRV(0, layer.texture))
                         .addItem(nvrhi::BindingSetItem::Sampler(0, frost.sampler));
        return device.createBindingSet(items, made.layout);
    };
    frost.behind = reads(frost.shrink, picture);
    frost.across = reads(frost.blur, frost.small[0]);
    frost.down = reads(frost.blur, frost.small[1]);
    frost.done = reads(frost.sheet, frost.small[0]);

    return frost.behind && frost.across && frost.down && frost.done;
}


// Runs when the card's work is written down and the list has come to this sheet. Everything before
// the sheet is in the picture by then and nothing after it is.
static void frost(const ImDrawList*, const ImDrawCmd* command) {
    const card::Stage& stage = card::stage();
    const card::Layer& picture = stage.picture;
    const card::Frost& frost = stage.frost;
    const Placed& sheet = *static_cast<const Placed*>(command->UserCallbackData);

    // The part of the picture that's behind the sheet.
    int left = std::max(0, int(sheet.low.x));
    int top = std::max(0, int(sheet.low.y));
    int wide = std::min(picture.width, int(std::ceil(sheet.high.x))) - left;
    int tall = std::min(picture.height, int(std::ceil(sheet.high.y))) - top;
    if (wide <= 0 || tall <= 0) {
        return;
    }

    // The same part in the small pictures, whose top left corner it fills.
    int across = (wide + shrunk - 1) / shrunk;
    int down = (tall + shrunk - 1) / shrunk;
    auto part = nvrhi::ViewportState().addViewportAndScissorRect(
        nvrhi::Viewport(float(across), float(down)));

    auto wholeWidth = float(picture.width);
    auto wholeHeight = float(picture.height);
    ImVec2 speck{1.0f / float(frost.small[0].width), 1.0f / float(frost.small[0].height)};
    ImVec2 used{float(across) * speck.x, float(down) * speck.y};

    Push shrinking{
        .from = {float(left) / wholeWidth, float(top) / wholeHeight},
        .used = {float(wide) / wholeWidth, float(tall) / wholeHeight},
        .pixel = {1 / wholeWidth, 1 / wholeHeight},
        .pace = {1.0f / float(across), 1.0f / float(down)},
    };
    card::draw(stage.commands, frost.shrink, frost.behind, frost.small[0], part, triangle,
               &shrinking, sizeof(shrinking));

    auto sigma = [&](int pixels, int whole) {
        float each = sheet.sigma * float(pixels) / float(whole);
        return std::sqrt(std::max(least, each * each - already));
    };

    Push blurring{.used = used, .pixel = speck};
    blurring.pace = {1.0f / float(across), 0};
    blurring.sigma = sigma(across, wide);
    card::draw(stage.commands, frost.blur, frost.across, frost.small[1], part, triangle,
               &blurring, sizeof(blurring));

    blurring.pace = {0, 1.0f / float(down)};
    blurring.sigma = sigma(down, tall);
    card::draw(stage.commands, frost.blur, frost.down, frost.small[0], part, triangle,
               &blurring, sizeof(blurring));

    Push showing{
        .box = {sheet.low.x, sheet.low.y, sheet.high.x - sheet.low.x, sheet.high.y - sheet.low.y},
        .seen = {float(left), float(top), float(wide), float(tall)},
        .tint = ImGui::ColorConvertU32ToFloat4(sheet.glass.tint),
        .reach = {2 / wholeWidth, 2 / wholeHeight},
        .used = used,
        .pixel = speck,
        .radius = sheet.radius,
        .rich = sheet.glass.rich,
        .glow = sheet.glass.glow,
    };
    auto view = card::view(picture, card::clip(command->ClipRect, picture));
    card::draw(stage.commands, frost.sheet, frost.done, picture, view, square, &showing,
               sizeof(showing));
}


void glass::draw(const Pen& pen, const Box& box, float radius, const Glass& glass) {
    Placed sheet{
        .low = pen.low(box),
        .high = pen.high(box),
        .radius = radius * pen.scale,
        .sigma = glass.blur * pen.scale,
        .glass = glass,
    };
    pen.list->AddCallback(frost, &sheet, sizeof(sheet));
}

} // namespace orrery::ui
