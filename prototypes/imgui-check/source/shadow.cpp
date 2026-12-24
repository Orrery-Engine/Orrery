#include "shadow.h"
#include <cmath>
#include <memory>

// The blur is worked out for each pixel. Along x a blurred edge has an exact answer, and along y it is summed in strips, which
// is how the round corners come in.
static const char* source = R"(
cbuffer Constants : register(b0) { float4 box; float4 cast; float radius; float castRadius; float sigma; float inside; };

float2 erf(float2 x) {
    float2 a = abs(x);
    float2 r = 1 + (0.278393 + (0.230389 + 0.078108 * a * a) * a) * a;
    r *= r;
    return sign(x) * (1 - 1 / (r * r));
}

float soft(float2 at) {
    if (sigma < 0.01) return cover(at, cast, castRadius);
    float2 middle = at - cast.xy - cast.zw / 2, extent = cast.zw / 2;
    float low = clamp(-3 * sigma, middle.y - extent.y, middle.y + extent.y);
    float high = clamp(3 * sigma, middle.y - extent.y, middle.y + extent.y);
    const int strips = 16;
    float wide = (high - low) / strips, sum = 0;
    for (int index = 0; index < strips; index++) {
        float y = low + wide * (index + 0.5);
        float into = min(extent.y - castRadius - abs(middle.y - y), 0);
        float reach = extent.x - castRadius + sqrt(max(0, castRadius * castRadius - into * into));
        float2 ends = 0.5 + 0.5 * erf((middle.x + float2(-reach, reach)) * sqrt(0.5) / sigma);
        sum += (ends.y - ends.x) * exp(-y * y / (2 * sigma * sigma)) / (sqrt(6.2831853) * sigma) * wide;
    }
    return sum;
}

float4 shade(float2 at, float4 colour) {
    float own = cover(at, box, radius);
    colour.a *= inside ? own * (1 - soft(at)) : soft(at) * (1 - own);
    return colour;
}
)";

struct Constants {
    ImVec4 box, cast;
    float radius, castRadius, sigma, inside;
};

static std::unique_ptr<Shader> shader;

void shadow::load(ID3D11Device* device) { shader = std::make_unique<Shader>(device, source, unsigned(sizeof(Constants))); }

void shadow::draw(const Pen& pen, const Box& box, float radius, std::span<const Shadow> shadows) {
    auto low = pen.low(box), high = pen.high(box);
    for (const auto& each : shadows) {
        float grow = (each.inside ? -each.spread : each.spread) * pen.scale;
        float down = each.down * pen.scale;
        Constants constants{
            {low.x, low.y, high.x - low.x, high.y - low.y},
            {low.x - grow, low.y - grow + down, high.x - low.x + 2 * grow, high.y - low.y + 2 * grow},
            radius * pen.scale, radius * pen.scale + grow,
            // CSS gives a blur as twice the standard deviation.
            each.blur * pen.scale / 2, each.inside ? 1.0f : 0.0f};
        float reach = each.inside ? 0 : each.spread + each.blur * 1.5f + std::abs(each.down) + 1;
        shader->draw(pen, box.inset(-reach), each.colour, &constants);
    }
}
