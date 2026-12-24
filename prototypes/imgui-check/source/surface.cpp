#include "surface.h"
#include "look.h"
#include <memory>

// The light at each fourteenth of the edge, as edges.js works it out from the room: its colour, and how strongly it shows.
struct Stop {
    unsigned colour;
    float strength;
};
// What the page gives the inspector with the scene list and the shelf put away, when the dark end of the room is beside it.
static constexpr Stop faint[14] = {
    {0xffaf6a, 0}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f},
    {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f}, {0xffaf6a, 0.01f},
};
// What it gives the scene list's edge at 1920 by 1080 as the page opens, with the moon on its upper half and the candles on its
// lower. It's there to try the shader by, since the inspector's own light is too weak to see.
static constexpr Stop strong[14] = {
    {0xffecf9, 0.06f}, {0xd1daff, 0.11f}, {0xaccaff, 0.17f}, {0xc1d3ff, 0.16f}, {0xced9ff, 0.19f}, {0xcbd7ff, 0.27f}, {0xffdedb, 0.25f},
    {0xffba89, 0.26f}, {0xffb06e, 0.35f}, {0xffac65, 0.45f}, {0xffab62, 0.51f}, {0xffab62, 0.54f}, {0xffab62, 0.53f}, {0xffac63, 0.43f},
};
// How far across the face the light reaches, in the page's pixels.
static constexpr float reach = 150;

static const char* source = R"(
cbuffer Constants : register(b0) { float4 box; float4 face; float4 edge; float4 stops[14]; float radius; float hair; float reach; float caught; float kept; };

float4 shade(float2 at, float4 colour) {
    float across = at.x - box.x, down = saturate((at.y - box.y) / box.w) * 13;
    int stop = min(int(down), 12);
    // Each stop's colour comes already multiplied by its strength, which is how CSS blends along a gradient.
    float4 light = lerp(stops[stop], stops[stop + 1], down - stop);
    // From the bottom up: the plain line, the light, and the plain line again as it gets further from the view.
    float3 under = edge.rgb * (1 - light.a) + light.rgb;
    under = lerp(under, edge.rgb, lerp(kept, 1, saturate(across / (reach * 1.4))));

    // The face is thinned where the light lands, in three steps.
    float far = (across - hair) / reach;
    float thin = far < 0.22 ? lerp(1, 0.52, max(far, 0) / 0.22) : far < 0.5 ? lerp(0.52, 0.2, (far - 0.22) / 0.28) : lerp(0.2, 0, saturate((far - 0.5) / 0.5));
    float inner = cover(at, box + float4(hair, hair, -2 * hair, -2 * hair), radius - hair);
    return float4(lerp(under, face.rgb, (1 - caught * thin) * inner), cover(at, box, radius));
}
)";

struct Constants {
    ImVec4 box, face, edge, stops[14];
    float radius, hair, reach, caught, kept, unused[3];
};

static std::unique_ptr<Shader> shader;
static const Stop* stops = faint;

void surface::load(ID3D11Device* device, bool glow) {
    shader = std::make_unique<Shader>(device, source, unsigned(sizeof(Constants)));
    stops = glow ? strong : faint;
}

void surface::draw(const Pen& pen, const Box& box) {
    auto low = pen.low(box), high = pen.high(box);
    Constants constants{{low.x, low.y, high.x - low.x, high.y - low.y}, ImGui::ColorConvertU32ToFloat4(pen.look.panel), ImGui::ColorConvertU32ToFloat4(pen.look.edge)};
    for (int index = 0; index < 14; index++) {
        auto [colour, strength] = stops[index];
        auto full = ImGui::ColorConvertU32ToFloat4(paint(colour));
        constants.stops[index] = {full.x * strength, full.y * strength, full.z * strength, strength};
    }
    constants.radius = look::wide * pen.scale;
    constants.hair = pen.hair() * pen.scale;
    constants.reach = reach * pen.scale;
    constants.caught = pen.look.caught;
    constants.kept = pen.look.kept;
    shader->draw(pen, box, IM_COL32_WHITE, &constants);
}
