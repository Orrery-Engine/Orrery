#include "glass.h"
#include <d3dcompiler.h>
#include <imgui_impl_dx11.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

// How many of the screen's pixels go into one of the small picture that is blurred. A blur this wide leaves nothing finer to see.
static constexpr int shrunk = 8;

// One triangle that covers whatever is being drawn into.
static const char* corners = R"(
void main(uint id : SV_VertexID, out float4 at : SV_POSITION, out float2 uv : TEXCOORD0) {
    uv = float2((id << 1) & 2, id & 2);
    at = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
)";
static const char* before = R"(
cbuffer Constants : register(b0) { float2 pace; float sigma; };
Texture2D picture : register(t0);
SamplerState mirrored : register(s0);
)";
// `pace` is one pixel of the small picture. Each of the sixteen looks falls between four pixels, so all 64 count once.
static const char* shrinking = R"(
float4 main(float4 at : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {
    float4 sum = 0;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) sum += picture.SampleLevel(mirrored, uv + (float2(x, y) - 1.5) / 4 * pace, 0);
    return sum / 16;
}
)";
// One direction at a time, and `pace` is one pixel that way.
static const char* blurring = R"(
float4 main(float4 at : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {
    float4 sum = 0;
    float all = 0;
    int reach = ceil(3 * sigma);
    for (int index = -reach; index <= reach; index++) {
        float weight = exp(-index * index / (2 * sigma * sigma));
        sum += picture.SampleLevel(mirrored, uv + index * pace, 0) * weight;
        all += weight;
    }
    return sum / all;
}
)";
static const char* sheet = R"(
cbuffer Constants : register(b0) { float4 box; float4 seen; float radius; float rich; float glow; };
Texture2D picture : register(t0);
SamplerState smooth : register(s0);

float4 shade(float2 at, float4 colour) {
    float3 light = picture.Sample(smooth, (at - seen.xy) / seen.zw).rgb;
    // CSS stops at white and black after each step, and so does this.
    light = saturate(lerp(dot(light, float3(0.213, 0.715, 0.072)), light, rich));
    light = saturate(light * glow);
    return float4(lerp(light, colour.rgb, colour.a), cover(at, box, radius));
}
)";

struct Pass {
    ImVec2 pace;
    float sigma, unused;
};
struct Constants {
    ImVec4 box, seen;
    float radius, rich, glow, unused;
};

// A picture that can be drawn into and then drawn from.
struct Layer {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> target;
};

static ComPtr<ID3D11Device> device;
static ComPtr<ID3D11VertexShader> cover;
static ComPtr<ID3D11PixelShader> shrink, blur;
static ComPtr<ID3D11Buffer> buffer;
static ComPtr<ID3D11SamplerState> mirrored;
static std::unique_ptr<Shader> shader;

// The part of the window behind the glass, in the screen's pixels, and the blur's standard deviation in the same.
static struct {
    int left, top, wide, tall;
    float sigma;
} behind;
static Layer copy, tiny[2];
static int across, down;
// What was behind the glass when it was last blurred.
static std::vector<char> blurred;

static void check(HRESULT code) {
    if (FAILED(code)) throw std::runtime_error("The graphics card couldn't make the glass.");
}

static ComPtr<ID3DBlob> compile(const std::string& source, const char* kind) {
    ComPtr<ID3DBlob> code, fault;
    if (FAILED(D3DCompile(source.data(), source.size(), nullptr, nullptr, nullptr, "main", kind, 0, 0, &code, &fault)))
        throw std::runtime_error(fault ? static_cast<const char*>(fault->GetBufferPointer()) : "A shader didn't compile.");
    return code;
}

void glass::load(ID3D11Device* card) {
    device = card;
    auto code = compile(corners, "vs_4_0");
    check(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &cover));
    code = compile(std::string(before) + shrinking, "ps_4_0");
    check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shrink));
    code = compile(std::string(before) + blurring, "ps_4_0");
    check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &blur));

    CD3D11_BUFFER_DESC about(sizeof(Pass), D3D11_BIND_CONSTANT_BUFFER);
    check(device->CreateBuffer(&about, nullptr, &buffer));
    // Past its edge the blur sees what's inside again, as Chrome's does. If it saw what is really there, something bright beside
    // the box would bleed in along its edge.
    CD3D11_SAMPLER_DESC looks(D3D11_DEFAULT);
    looks.AddressU = looks.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
    check(device->CreateSamplerState(&looks, &mirrored));
    shader = std::make_unique<Shader>(device.Get(), sheet, unsigned(sizeof(Constants)));
}

static Layer layer(int wide, int tall, DXGI_FORMAT format) {
    CD3D11_TEXTURE2D_DESC about(format, UINT(wide), UINT(tall), 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
    Layer layer;
    check(device->CreateTexture2D(&about, nullptr, &layer.texture));
    check(device->CreateShaderResourceView(layer.texture.Get(), nullptr, &layer.view));
    check(device->CreateRenderTargetView(layer.texture.Get(), nullptr, &layer.target));
    return layer;
}

// Runs while Dear ImGui's list is being drawn, when everything before the glass is in the window and nothing after it is.
static void frost(const ImDrawList*, const ImDrawCmd*) {
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    ComPtr<ID3D11RenderTargetView> window;
    ComPtr<ID3D11Resource> drawn;
    context->OMGetRenderTargets(1, &window, nullptr);
    window->GetResource(&drawn);
    D3D11_BOX part{UINT(behind.left), UINT(behind.top), 0, UINT(behind.left + behind.wide), UINT(behind.top + behind.tall), 1};
    context->CopySubresourceRegion(copy.texture.Get(), 0, 0, 0, 0, drawn.Get(), 0, &part);

    CD3D11_VIEWPORT size(0.0f, 0.0f, float(across), float(down));
    context->RSSetViewports(1, &size);
    context->RSSetState(nullptr);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->IASetInputLayout(nullptr);
    context->VSSetShader(cover.Get(), nullptr, 0);
    context->PSSetSamplers(0, 1, mirrored.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, buffer.GetAddressOf());
    auto pass = [&](ID3D11PixelShader* pixel, const Layer& from, const Layer& to, const Pass& about) {
        // A picture can't be drawn from and into at once, so the last one is let go first.
        ID3D11ShaderResourceView* none = nullptr;
        context->PSSetShaderResources(0, 1, &none);
        context->OMSetRenderTargets(1, to.target.GetAddressOf(), nullptr);
        context->PSSetShaderResources(0, 1, from.view.GetAddressOf());
        context->UpdateSubresource(buffer.Get(), 0, nullptr, &about, 0, 0);
        context->PSSetShader(pixel, nullptr, 0);
        context->Draw(3, 0);
    };
    // Shrinking and enlarging blur a little by themselves, by a twelfth and a sixth of a small pixel squared.
    auto sigma = [&](int pixels, int whole) { return std::sqrt(std::max(0.1f, std::pow(behind.sigma * pixels / whole, 2.0f) - 1 / 4.0f)); };
    pass(shrink.Get(), copy, tiny[0], {{1.0f / across, 1.0f / down}});
    pass(blur.Get(), tiny[0], tiny[1], {{1.0f / across, 0}, sigma(across, behind.wide)});
    pass(blur.Get(), tiny[1], tiny[0], {{0, 1.0f / down}, sigma(down, behind.tall)});
    context->OMSetRenderTargets(1, window.GetAddressOf(), nullptr);
}

void glass::draw(const Pen& pen, const Box& box, float radius, const Glass& glass) {
    auto low = pen.low(box), high = pen.high(box), window = ImGui::GetIO().DisplaySize;
    int left = std::max(0, int(low.x)), top = std::max(0, int(low.y));
    int wide = std::min(int(window.x), int(high.x)) - left, tall = std::min(int(window.y), int(high.y)) - top;
    if (wide <= 0 || tall <= 0) return;

    if (!copy.texture || wide != behind.wide || tall != behind.tall) {
        across = (wide + shrunk - 1) / shrunk;
        down = (tall + shrunk - 1) / shrunk;
        copy = layer(wide, tall, DXGI_FORMAT_R8G8B8A8_UNORM);
        // With eight bits the steps from one level to the next come out as squares, since the glass more than doubles every difference.
        for (auto& each : tiny) each = layer(across, down, DXGI_FORMAT_R16G16B16A16_FLOAT);
    }
    behind = {left, top, wide, tall, glass.blur * pen.scale};

    // The corners and the shaders' numbers say everything about what's drawn so far, as long as no picture changes its pixels.
    // They're kept whole, since comparing them is many times quicker than working out a hash.
    std::vector<char> now;
    auto keep = [&](const void* from, size_t size) { now.insert(now.end(), static_cast<const char*>(from), static_cast<const char*>(from) + size); };
    keep(&behind, sizeof behind);
    keep(pen.list->VtxBuffer.Data, size_t(pen.list->VtxBuffer.size_in_bytes()));
    keep(pen.list->_CallbacksDataBuf.Data, size_t(pen.list->_CallbacksDataBuf.size_in_bytes()));
    if (now != blurred) {
        pen.list->AddCallback(frost);
        pen.list->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState);
        blurred = std::move(now);
    }

    Constants constants{{low.x, low.y, high.x - low.x, high.y - low.y}, {float(left), float(top), float(wide), float(tall)}, radius * pen.scale, glass.rich, glass.glow};
    shader->draw(pen, box, glass.tint, &constants, ImTextureID(tiny[0].view.Get()));
}
