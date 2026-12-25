// A shadow is a box of ours in Dear ImGui's list, drawn by shadow.slang.
#include "ui/shadow.h"

#include "render/shader.h"
#include "ui/card.h"

#include <ranges>

namespace orrery::ui {

namespace {

// How many corners a box has.
constexpr uint32_t corners = 4;


// shadow.slang's push constants.
struct Push {
    ImVec4 box, cast;
    ImVec4 colour;
    ImVec2 reach;
    float radius, castRadius;
    float sigma;
    float inside;
};

} // namespace


Result<card::Shade> shadow::make(nvrhi::IDevice& device, render::Shaders& shaders) {
    auto numbers = nvrhi::BindingLayoutItem::PushConstants(0, sizeof(Push));
    auto made = card::make(device, shaders,
                           {
                               .file = "shadow.slang",
                               .vertex = "vertex",
                               .pixel = "pixel",
                               .bindings = {numbers},
                               .blend = card::over(),
                               .shape = nvrhi::PrimitiveType::TriangleStrip,
                           });
    if (!made.ok()) {
        return made.error();
    }

    auto item = nvrhi::BindingSetItem::PushConstants(0, sizeof(Push));
    auto reads = device.createBindingSet(nvrhi::BindingSetDesc().addItem(item),
                                         made.value().layout);
    if (!reads) {
        return card::unmade();
    }

    return card::Shade{made.value(), reads};
}


// Runs when the card's work is written down and the list has come to this shadow.
static void cast(const ImDrawList*, const ImDrawCmd* command) {
    const card::Stage& stage = card::stage();
    Push push = *static_cast<const Push*>(command->UserCallbackData);
    push.reach = {2.0f / float(stage.picture.width), 2.0f / float(stage.picture.height)};

    auto view = card::view(stage.picture, card::clip(command->ClipRect, stage.picture));
    card::draw(stage.commands, stage.shade.made, stage.shade.reads, stage.picture, view, corners,
               &push, sizeof(push));
}


void shadow::draw(const Pen& pen, const Box& box, float radius, std::span<const Shadow> shadows) {
    ImVec2 low = pen.low(box);
    ImVec2 high = pen.high(box);
    ImVec2 size{high.x - low.x, high.y - low.y};

    // The last goes first, so that the first ends up on top.
    for (const Shadow& each : shadows | std::views::reverse) {
        float grow = (each.inside ? -each.spread : each.spread) * pen.scale;
        float down = each.down * pen.scale;

        Push push{
            .box = {low.x, low.y, size.x, size.y},
            .cast = {low.x - grow, low.y - grow + down, size.x + 2 * grow, size.y + 2 * grow},
            .colour = ImGui::ColorConvertU32ToFloat4(each.colour),
            .radius = radius * pen.scale,
            .castRadius = radius * pen.scale + grow,
            // CSS gives a blur as twice the standard deviation.
            .sigma = each.blur * pen.scale / 2,
            .inside = each.inside ? 1.0f : 0.0f,
        };
        pen.list->AddCallback(cast, &push, sizeof(push));
    }
}

} // namespace orrery::ui
