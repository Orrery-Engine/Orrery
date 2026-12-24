#include "shader.h"
#include <cstring>
#include <d3dcompiler.h>
#include <imgui_impl_dx11.h>
#include <stdexcept>
#include <string>
#include <vector>

// `cover` is how much of a pixel a rounded box covers, which every shape here needs for its corners.
static const char* before = R"(
float cover(float2 at, float4 box, float radius) {
    float2 away = abs(at - box.xy - box.zw / 2) - box.zw / 2 + radius;
    return saturate(0.5 - (length(max(away, 0)) + min(max(away.x, away.y), 0) - radius));
}
)";
static const char* after = R"(
float4 main(float4 at : SV_POSITION, float4 colour : COLOR0, float2 uv : TEXCOORD0) : SV_TARGET { return shade(at.xy, colour); }
)";

Shader::Shader(ID3D11Device* device, const char* source, unsigned size) : size(size) {
    auto whole = std::string(before) + source + after;
    Microsoft::WRL::ComPtr<ID3DBlob> code, fault;
    if (FAILED(D3DCompile(whole.data(), whole.size(), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &code, &fault)))
        throw std::runtime_error(fault ? static_cast<const char*>(fault->GetBufferPointer()) : "A shader didn't compile.");
    device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &pixel);

    CD3D11_BUFFER_DESC about(size, D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
    device->CreateBuffer(&about, nullptr, &buffer);
}

void Shader::draw(const Pen& pen, const Box& area, ImU32 colour, const void* constants, ImTextureID picture) const {
    // Dear ImGui draws later, so the shader and its constants travel together in the bytes it copies.
    const Shader* self = this;
    std::vector<char> packed(sizeof self + size);
    std::memcpy(packed.data(), &self, sizeof self);
    std::memcpy(packed.data() + sizeof self, constants, size);

    pen.list->AddCallback(bind, packed.data(), packed.size());
    if (picture == ImTextureID_Invalid) pen.list->AddRectFilled(pen.low(area), pen.high(area), colour);
    else pen.list->AddImage(picture, pen.low(area), pen.high(area), {0, 0}, {1, 1}, colour);
    pen.list->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState);
}

void Shader::bind(const ImDrawList*, const ImDrawCmd* command) {
    auto packed = static_cast<const char*>(command->UserCallbackData);
    const Shader* self;
    std::memcpy(&self, packed, sizeof self);

    auto context = static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState)->DeviceContext;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(context->Map(self->buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, packed + sizeof self, self->size);
    context->Unmap(self->buffer.Get(), 0);
    context->PSSetShader(self->pixel.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, self->buffer.GetAddressOf());
}
