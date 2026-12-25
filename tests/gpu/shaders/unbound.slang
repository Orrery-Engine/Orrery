// One triangle, and two pixel parts for a pipeline that binds nothing. reads asks for a texture, so
// no pipeline can be made of it.

Texture2D<float4> unmentioned : register(t0);

[shader("vertex")]
float4 vertex(uint index : SV_VertexID) : SV_Position {
    static const float2 corners[3] = {float2(-1, 1), float2(3, 1), float2(-1, -3)};
    return float4(corners[index], 0, 1);
}

[shader("pixel")]
float4 plain() : SV_Target {
    return float4(1, 1, 1, 1);
}

[shader("pixel")]
float4 reads(float4 position : SV_Position) : SV_Target {
    return unmentioned.Load(int3(position.xy, 0));
}
