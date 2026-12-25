// Lights each pixel of an eye's surfaces with every sun, tracing one ray toward each to find out
// whether it can see the surface. Everything is in the camera's own axes, the rays included.

#include "picture.slang"

// A surface's roughness until its own is read.
static const float rough = 1;

// What a surface that isn't metal reflects head on.
static const float headOn = 0.04;

// Metres a shadow ray starts off its surface, so that it doesn't meet the surface it left.
static const float bias = 0.001;

// Metres a shadow ray goes before it's taken to have reached the sun.
static const float reach = 1e30;

static const float pi = 3.14159265;

struct Push {
    float4 projection; // across, up, and the two numbers that give the depth
    float4 axes[3];    // the camera's right, up and back in the world
    float4 blank;      // what shows where there's no object
    float2 size;       // of the picture, in pixels
    float exposure;    // what light is multiplied by to give the picture
    uint suns;
};

// light.cpp fills them.
struct Sun {
    float4 toward; // the way to it
    float4 lux;    // red, green and blue
};

ConstantBuffer<Push> push : register(b0);
Texture2D<float4> colours : register(t0);
Texture2D<float4> normals : register(t1);
Texture2D<float> depths : register(t2);
Texture2D<uint> objects : register(t3);
RaytracingAccelerationStructure scene : register(t4);
StructuredBuffer<Sun> suns : register(t5);


// What a surface sends to the eye of the light that arrives from one way, which is Appendix B of
// the glTF 2.0 specification for a surface with no metal in it.
float3 reflected(float3 base, float3 normal, float3 eye, float3 sun) {
    float alpha = rough * rough;
    float square = alpha * alpha;
    float3 half = normalize(eye + sun);
    float facing = dot(normal, sun);
    float seen = abs(dot(normal, eye));
    float level = dot(normal, half);

    float spread = level * level * (square - 1) + 1;
    float distribution = square / (pi * spread * spread);
    float visibility = 0.5 / (facing * sqrt(seen * seen * (1 - square) + square) +
                              seen * sqrt(facing * facing * (1 - square) + square));
    float fresnel = headOn + (1 - headOn) * pow(1 - abs(dot(eye, half)), 5);

    return lerp(base / pi, visibility * distribution, fresnel);
}


// Whether anything is between the point and the sun.
bool blocked(float3 from, float3 toward) {
    RayDesc ray;
    ray.Origin = from;
    ray.Direction = toward;
    ray.TMin = 0;
    ray.TMax = reach;

    // Only whether there's a hit matters, so the first one ends the search.
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> query;
    query.TraceRayInline(scene, RAY_FLAG_NONE, 0xFF, ray);
    query.Proceed();

    return query.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
}


[shader("pixel")]
float4 pixel(float4 position : SV_Position) : SV_Target {
    int3 at = int3(position.xy, 0);
    if (objects.Load(at) == 0) {
        return push.blank;
    }

    // The point this pixel shows, worked back from its depth.
    float ahead = push.projection.w / (depths.Load(at) + push.projection.z);
    float2 across = position.xy / push.size * float2(2, -2) + float2(-1, 1);
    float3 point = float3(across * ahead / push.projection.xy, -ahead);

    float3 stored = normals.Load(at).xyz;
    float3 normal = normalize(float3(dot(push.axes[0].xyz, stored),
                                     dot(push.axes[1].xyz, stored),
                                     dot(push.axes[2].xyz, stored)));
    float3 eye = normalize(-point);
    float3 base = colours.Load(at).rgb;

    float3 light = 0;
    for (uint index = 0; index < push.suns; index++) {
        Sun sun = suns[index];
        float facing = dot(normal, sun.toward.xyz);
        if (facing <= 0 || blocked(point + normal * bias, sun.toward.xyz)) {
            continue;
        }

        light += reflected(base, normal, eye, sun.toward.xyz) * sun.lux.rgb * facing;
    }

    return float4(encoded(saturate(light * push.exposure)), 1);
}
