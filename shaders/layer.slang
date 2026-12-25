// Puts one layer of an eye's buffers in its picture, with one triangle over the whole of it.

struct Push {
    float4 blank; // what shows where there's no object
    uint normal;  // 1 for the normals, 0 for the colours
};

[[vk::push_constant]] ConstantBuffer<Push> push : register(b0);
Texture2D<float4> colours : register(t0);
Texture2D<float4> normals : register(t1);
Texture2D<uint> objects : register(t2);

// The sRGB curve, as the picture's own format puts none on it.
float3 encoded(float3 linear) {
    return select(linear <= 0.0031308, linear * 12.92, 1.055 * pow(linear, 1 / 2.4) - 0.055);
}

[shader("vertex")]
float4 vertex(uint index : SV_VertexID) : SV_Position {
    // Twice as wide and as tall as the picture, so that one triangle covers it.
    static const float2 corners[3] = {float2(-1, 1), float2(3, 1), float2(-1, -3)};
    return float4(corners[index], 0, 1);
}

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
