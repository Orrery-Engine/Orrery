// Every mesh's surface into an eye's buffers: its colour, its normal and which object it is. The
// card keeps the depth.

// Where one object is. view takes the model to the camera's own axes, a row for each, and normal
// takes its normals into the world. surface.cpp fills them.
struct Instance {
    float4 view[3];
    float4 normal[3];
};

struct Push {
    float4 colour;     // the surface's, linear
    float4 projection; // across, up, and the two numbers that give the depth
    uint first;        // where this model's objects start among the instances
};

[[vk::push_constant]] ConstantBuffer<Push> push : register(b0);
StructuredBuffer<Instance> instances : register(t0);

struct Corner {
    float3 position : POSITION;
    float3 normal : NORMAL;
};

struct Shaded {
    float4 position : SV_Position;
    float3 normal : NORMAL;
    nointerpolation uint object : OBJECT;
};

struct Buffers {
    float4 colour : SV_Target0;
    float4 normal : SV_Target1;
    uint object : SV_Target2;
};

[shader("vertex")]
Shaded vertex(Corner corner, uint instance : SV_InstanceID) {
    uint index = push.first + instance;
    Instance placed = instances[index];

    float4 point = float4(corner.position, 1);
    float3 seen = float3(dot(placed.view[0], point), dot(placed.view[1], point), dot(placed.view[2], point));

    Shaded shaded;
    // The camera looks down -Z, so how far ahead a point is comes to -seen.z.
    shaded.position = float4(seen.xy * push.projection.xy, seen.z * push.projection.z + push.projection.w, -seen.z);
    shaded.normal = float3(dot(placed.normal[0].xyz, corner.normal),
                           dot(placed.normal[1].xyz, corner.normal),
                           dot(placed.normal[2].xyz, corner.normal));
    // 0 stands for no object.
    shaded.object = index + 1;
    return shaded;
}

[shader("pixel")]
Buffers pixel(Shaded shaded) {
    Buffers buffers;
    buffers.colour = float4(push.colour.rgb, 1);
    buffers.normal = float4(normalize(shaded.normal), 0);
    buffers.object = shaded.object;
    return buffers;
}
