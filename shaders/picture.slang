// What a pass that fills a whole picture needs: the triangle that covers it, and the sRGB curve.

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
