// One red triangle, for the capture to draw while there's nothing else to draw.

[shader("vertex")]
float4 vertex(uint index : SV_VertexID) : SV_Position {
    // Top middle, bottom right, bottom left. Clockwise on screen is the side that isn't culled.
    static const float2 corners[3] = {float2(0, 1), float2(1, -1), float2(-1, -1)};
    return float4(corners[index], 0, 1);
}

[shader("pixel")]
float4 pixel() : SV_Target {
    return float4(1, 0, 0, 1);
}
