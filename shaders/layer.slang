// Puts one layer of an eye's buffers in its picture, with one triangle over the whole of it.

#include "picture.slang"

struct Push {
    float4 blank; // what shows where there's no object
    uint normal;  // 1 for the normals, 0 for the colours
};

ConstantBuffer<Push> push : register(b0);
Texture2D<float4> colours : register(t0);
Texture2D<float4> normals : register(t1);
Texture2D<uint> objects : register(t2);

[shader("pixel")]
float4 pixel(float4 position : SV_Position) : SV_Target {
    int3 at = int3(position.xy, 0);
    if (objects.Load(at) == 0) {
        return push.blank;
    }
    if (push.normal == 1) {
        return float4(normals.Load(at).xyz * 0.5 + 0.5, 1);
    }
    return float4(encoded(colours.Load(at).rgb), 1);
}
