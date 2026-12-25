// Frosted glass. What's drawn behind a box is shrunk, blurred across and then down, and put back in
// the box's rounded shape, richer and brighter and under the glass's own tint.

struct Push {
    // The sheet, in the picture's pixels: the box, the part of the picture that shows through it,
    // and the glass's own colour.
    float4 box;
    float4 seen;
    float4 tint;

    float2 reach; // how far across the picture one pixel goes, where the picture is 2 across

    // The part of the texture that's looked at, and one of its pixels, where the whole is 1 across.
    float2 from;
    float2 used;
    float2 pixel;

    float2 pace;  // one pixel of the small picture, along the way that's being blurred
    float sigma;  // the blur's standard deviation, in those pixels
    float radius;
    float rich;
    float glow;
};

ConstantBuffer<Push> push : register(b0);
Texture2D<float4> picture : register(t0);
SamplerState smoothly : register(s0);

struct Spot {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

// One triangle that covers whatever is being drawn into.
[shader("vertex")]
Spot whole(uint index : SV_VertexID) {
    Spot spot;
    spot.uv = float2((index << 1) & 2, index & 2);
    spot.position = float4(spot.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return spot;
}

// Past the edge of the part behind the glass the blur sees what's inside again, mirrored, as
// Chrome's does. If it saw what is there, something bright beside the box would bleed in.
float4 look(float2 uv) {
    uv = frac(uv / 2) * 2;
    uv = min(uv, 2 - uv) * push.used;
    uv = clamp(uv, push.pixel / 2, push.used - push.pixel / 2);
    return picture.SampleLevel(smoothly, push.from + uv, 0);
}

// Each of the sixteen looks falls between four pixels, so all 64 behind a small one count once.
[shader("pixel")]
float4 shrink(Spot spot) : SV_Target {
    float4 sum = 0;

    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            sum += look(spot.uv + (float2(x, y) - 1.5) / 4 * push.pace);
        }
    }

    return sum / 16;
}

// One direction at a time.
[shader("pixel")]
float4 blur(Spot spot) : SV_Target {
    float4 sum = 0;
    float all = 0;
    int far = int(ceil(3 * push.sigma));

    for (int index = -far; index <= far; index++) {
        float weight = exp(-index * index / (2 * push.sigma * push.sigma));
        sum += look(spot.uv + index * push.pace) * weight;
        all += weight;
    }

    return sum / all;
}

[shader("vertex")]
float4 sheet(uint index : SV_VertexID) : SV_Position {
    // A pixel more all round, as an edge between two pixels colours both.
    float2 corner = float2(index & 1, index >> 1);
    float2 at = push.box.xy - 1 + corner * (push.box.zw + 2);
    return float4(at * push.reach * float2(1, -1) + float2(-1, 1), 0, 1);
}

[shader("pixel")]
float4 shown(float4 position : SV_Position) : SV_Target {
    float2 at = position.xy;
    float2 uv = (at - push.seen.xy) / push.seen.zw * push.used;
    uv = clamp(uv, push.pixel / 2, push.used - push.pixel / 2);
    float3 light = picture.SampleLevel(smoothly, uv, 0).rgb;

    // CSS stops at white and black after each step, and so does this. The three weights are its own
    // for how bright red, green and blue look.
    float grey = dot(light, float3(0.213, 0.715, 0.072));
    light = saturate(lerp(float3(grey), light, push.rich));
    light = saturate(light * push.glow);

    float2 away = abs(at - push.box.xy - push.box.zw / 2) - push.box.zw / 2 + push.radius;
    float outside = length(max(away, 0)) + min(max(away.x, away.y), 0) - push.radius;
    return float4(lerp(light, push.tint.rgb, push.tint.a), saturate(0.5 - outside));
}
