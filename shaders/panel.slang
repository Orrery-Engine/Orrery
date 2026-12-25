// The editor's own drawing: the letters and plain shapes that Dear ImGui lists, and then the whole
// picture of them put in the window.

struct Push {
    float2 reach; // how far across the picture one pixel goes, where the picture is 2 across
};

ConstantBuffer<Push> push : register(b0);
Texture2D<float4> picture : register(t0);
SamplerState smoothly : register(s0);

struct Corner {
    float2 position : POSITION; // in pixels from the top left
    float2 uv : TEXCOORD0;
    float4 colour : COLOR0;
};

struct Spot {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 colour : COLOR0;
};

[shader("vertex")]
Spot vertex(Corner corner) {
    Spot spot;
    spot.position = float4(corner.position * push.reach * float2(1, -1) + float2(-1, 1), 0, 1);
    spot.uv = corner.uv;
    spot.colour = corner.colour;
    return spot;
}

// A plain shape reads a white pixel that Dear ImGui keeps in the same texture as the letters. The
// colours are mixed as they're written, which is how a browser mixes them.
[shader("pixel")]
float4 pixel(Spot spot) : SV_Target {
    return spot.colour * picture.Sample(smoothly, spot.uv);
}

[shader("vertex")]
float4 whole(uint index : SV_VertexID) : SV_Position {
    // Twice as wide and as tall as the window, so that one triangle covers it.
    static const float2 corners[3] = {float2(-1, 1), float2(3, 1), float2(-1, -3)};
    return float4(corners[index], 0, 1);
}

[shader("pixel")]
float4 shown(float4 position : SV_Position) : SV_Target {
    uint2 size;
    picture.GetDimensions(size.x, size.y);

    // A window that has grown since the picture was drawn repeats its last row and column, which
    // are the backdrop, until the next frame.
    uint2 at = min(uint2(position.xy), size - 1);
    return float4(picture.Load(int3(at, 0)).rgb, 1);
}
