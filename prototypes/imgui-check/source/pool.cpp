#include "pool.h"
#include <memory>

// `.portrait.pool` in look.css: an ellipse of five stops over a gradient that gathers at the foot, over the dark.
static const char* source = R"(
cbuffer Constants : register(b0) { float4 box; float radius; float power; };

float4 shade(float2 at, float4 colour) {
    float2 place = (at - box.xy) / box.zw;
    float3 paint = colour.rgb;
    // Colours are multiplied by their alpha before they are mixed, as CSS does.
    float4 stops[5] = {
        float4(lerp(paint, 1, 0.6), 1) * saturate(power * 1.8), float4(paint, 1) * saturate(power * 1.5),
        float4(paint, 1) * power * 0.75, float4(paint, 1) * power * 0.18, float4(0, 0, 0, 0) };
    float ends[5] = { 0, 0.3, 0.56, 0.84, 1 };
    float far = length((place - float2(0.5, 0.58)) / float2(0.62, 0.44));
    float4 glow = stops[0];
    for (int index = 1; index < 5; index++) glow = lerp(glow, stops[index], saturate((far - ends[index - 1]) / (ends[index] - ends[index - 1])));

    float3 dark = lerp(float3(17, 17, 18) / 255, paint, power * 0.16 * place.y);
    return float4(glow.rgb + dark * (1 - glow.a), cover(at, box, radius) * colour.a);
}
)";

struct Constants {
    ImVec4 box;
    float radius, power, unused[2];
};

static std::unique_ptr<Shader> shader;

void pool::load(ID3D11Device* device) { shader = std::make_unique<Shader>(device, source, unsigned(sizeof(Constants))); }

void pool::draw(const Pen& pen, const Box& box, float radius, ImU32 colour, float power) {
    auto low = pen.low(box), high = pen.high(box);
    Constants constants{{low.x, low.y, high.x - low.x, high.y - low.y}, radius * pen.scale, power, {}};
    shader->draw(pen, box, colour, &constants);
}
