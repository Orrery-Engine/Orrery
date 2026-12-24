#include "surface.h"
#include "look.h"
#include <memory>

// How strongly the view lights each fourteenth of the edge, and in what colour. edges.js works these out from the room, and they're
// what it gives the inspector with the scene list and the shelf put away, when the dark end of the room is beside it.
static constexpr unsigned glow = 0xffaf6a;
static constexpr float strengths[] = {0, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f};
// How far across the face the light reaches, in the page's pixels.
static constexpr float reach = 150;

static const char* source = R"(
cbuffer Constants : register(b0) { float4 box; float4 face; float4 edge; float4 glow; float4 strengths[4]; float radius; float hair; float reach; float caught; float kept; };

float strength(int index) { return strengths[index / 4][index % 4]; }

float4 shade(float2 at, float4 colour) {
    float across = at.x - box.x, down = saturate((at.y - box.y) / box.w) * 13;
    int stop = min(int(down), 12);
    float light = lerp(strength(stop), strength(stop + 1), down - stop);
    // From the bottom up: the plain line, the light, and the plain line again as it gets further from the view.
    float3 under = lerp(edge.rgb, glow.rgb, light);
    under = lerp(under, edge.rgb, lerp(kept, 1, saturate(across / (reach * 1.4))));

    // The face is thinned where the light lands, in three steps.
    float far = (across - hair) / reach;
    float thin = far < 0.22 ? lerp(1, 0.52, max(far, 0) / 0.22) : far < 0.5 ? lerp(0.52, 0.2, (far - 0.22) / 0.28) : lerp(0.2, 0, saturate((far - 0.5) / 0.5));
    float inner = cover(at, box + float4(hair, hair, -2 * hair, -2 * hair), radius - hair);
    return float4(lerp(under, face.rgb, (1 - caught * thin) * inner), cover(at, box, radius));
}
)";

struct Constants {
    ImVec4 box, face, edge, glow;
    float strengths[16];
    float radius, hair, reach, caught, kept, unused[3];
};

static std::unique_ptr<Shader> shader;

void surface::load(ID3D11Device* device) { shader = std::make_unique<Shader>(device, source, unsigned(sizeof(Constants))); }

void surface::draw(const Pen& pen, const Box& box) {
    auto low = pen.low(box), high = pen.high(box);
    Constants constants{{low.x, low.y, high.x - low.x, high.y - low.y}, ImGui::ColorConvertU32ToFloat4(pen.look.panel), ImGui::ColorConvertU32ToFloat4(pen.look.edge), ImGui::ColorConvertU32ToFloat4(paint(glow))};
    std::copy(std::begin(strengths), std::end(strengths), constants.strengths);
    constants.radius = look::wide * pen.scale;
    constants.hair = pen.hair() * pen.scale;
    constants.reach = reach * pen.scale;
    constants.caught = pen.look.caught;
    constants.kept = pen.look.kept;
    shader->draw(pen, box, IM_COL32_WHITE, &constants);
}
