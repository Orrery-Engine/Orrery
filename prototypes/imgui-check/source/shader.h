#pragma once
// A pixel shader that fills one box, for what Dear ImGui has no drawing call of its own for.
#include "pen.h"
#include <d3d11.h>
#include <wrl/client.h>

class Shader {
public:
    // `source` holds an HLSL function `float4 shade(float2 at, float4 colour)` and a cbuffer of `size` bytes.
    Shader(ID3D11Device* device, const char* source, unsigned size);
    // Shades `area`, in the page's pixels. `constants` is copied, so it can be a local. A `picture` is bound to t0, with a smooth
    // sampler in s0.
    void draw(const Pen& pen, const Box& area, ImU32 colour, const void* constants, ImTextureID picture = ImTextureID_Invalid) const;

private:
    static void bind(const ImDrawList*, const ImDrawCmd* command);

    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel;
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    unsigned size;
};
