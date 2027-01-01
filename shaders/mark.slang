// Draws the outlined objects by themselves, writing which outline each is. outline.cpp fills the
// buffers, and outline.slang finds the edges of what's drawn here.

// Where one object is. view takes the model to the camera's own axes, a row for each.
struct Instance {
    float4 view[3];
    uint outline;
};

struct Push {
    float4 projection; // across, up, and the two numbers that give the depth
    uint first;        // where this model's objects start among the instances
};

ConstantBuffer<Push> push : register(b0);
StructuredBuffer<Instance> instances : register(t0);

struct Shaded {
    float4 position : SV_Position;
    nointerpolation uint outline : OUTLINE;
};

[shader("vertex")]
Shaded vertex(float3 position : POSITION, uint instance : SV_InstanceID) {
    Instance placed = instances[push.first + instance];

    float4 point = float4(position, 1);
    float3 seen;
    for (int row = 0; row < 3; row++) {
        seen[row] = dot(placed.view[row], point);
    }

    Shaded shaded;
    // The same sum as surface.slang's, so that the outline lies on what's drawn.
    float depth = seen.z * push.projection.z + push.projection.w;
    shaded.position = float4(seen.xy * push.projection.xy, depth, -seen.z);
    shaded.outline = placed.outline;
    return shaded;
}

[shader("pixel")]
uint pixel(Shaded shaded) : SV_Target {
    return shaded.outline;
}
