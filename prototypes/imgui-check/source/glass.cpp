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
cbuffer Constants : register(b0) { float2 used; float2 pixel; float2 pace; float sigma; };
Texture2D picture : register(t0);
SamplerState smooth : register(s0);

// Only `used` of the texture holds the picture. Past the picture's edge the blur sees what's inside again, as Chrome's does. If it saw
// what is really there, something bright beside the box would bleed in along its edge.
float4 look(float2 uv) {
    uv = frac(uv / 2) * 2;
    uv = min(uv, 2 - uv) * used;
    return picture.SampleLevel(smooth, clamp(uv, pixel / 2, used - pixel / 2), 0);
}
)";
// `pace` is one pixel of the small picture. Each of the sixteen looks falls between four pixels, so all 64 count once.
static const char* shrinking = R"(
float4 main(float4 at : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {
    float4 sum = 0;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) sum += look(uv + (float2(x, y) - 1.5) / 4 * pace);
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
        sum += look(uv + index * pace) * weight;
        all += weight;
    }
    return sum / all;
}
)";
static const char* sheet = R"(
cbuffer Constants : register(b0) { float4 box; float4 seen; float2 used; float2 pixel; float radius; float rich; float glow; float shown; };
Texture2D picture : register(t0);
SamplerState smooth : register(s0);

float4 shade(float2 at, float4 colour) {
    float3 light = picture.Sample(smooth, clamp((at - seen.xy) / seen.zw * used, pixel / 2, used - pixel / 2)).rgb;
    // CSS stops at white and black after each step, and so does this.
    light = saturate(lerp(dot(light, float3(0.213, 0.715, 0.072)), light, rich));
    light = saturate(light * glow);
    return float4(lerp(light, colour.rgb, colour.a), cover(at, box, radius) * shown);
}
)";

struct Pass {
    // How much of the texture that's looked at holds a picture, and the size of one of its pixels.
    ImVec2 used, pixel, pace;
    float sigma, unused;
};
struct Constants {
    ImVec4 box, seen;
    ImVec2 used, pixel;
    float radius, rich, glow, shown;
};

// A picture that can be drawn into and then drawn from.
struct Layer {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> target;
    int wide = 0, tall = 0;
};

static ComPtr<ID3D11Device> device;
static ComPtr<ID3D11VertexShader> cover;
static ComPtr<ID3D11PixelShader> shrink, blur;
static ComPtr<ID3D11Buffer> buffer;
static ComPtr<ID3D11SamplerState> looks;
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
    CD3D11_SAMPLER_DESC smooth(D3D11_DEFAULT);
    check(device->CreateSamplerState(&smooth, &looks));
    shader = std::make_unique<Shader>(device.Get(), sheet, unsigned(sizeof(Constants)));
}

void glass::forget() { blurred.clear(); }

static Layer layer(int wide, int tall, DXGI_FORMAT format) {
    CD3D11_TEXTURE2D_DESC about(format, UINT(wide), UINT(tall), 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
    Layer layer{.wide = wide, .tall = tall};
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
    D3D11_BOX taken{UINT(behind.left), UINT(behind.top), 0, UINT(behind.left + behind.wide), UINT(behind.top + behind.tall), 1};
    context->CopySubresourceRegion(copy.texture.Get(), 0, 0, 0, 0, drawn.Get(), 0, &taken);

    CD3D11_VIEWPORT size(0.0f, 0.0f, float(across), float(down));
    context->RSSetViewports(1, &size);
    context->RSSetState(nullptr);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->IASetInputLayout(nullptr);
    context->VSSetShader(cover.Get(), nullptr, 0);
    context->PSSetSamplers(0, 1, looks.GetAddressOf());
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
    ImVec2 whole{float(behind.wide) / copy.wide, float(behind.tall) / copy.tall}, part{float(across) / tiny[0].wide, float(down) / tiny[0].tall};
    ImVec2 grain{1.0f / copy.wide, 1.0f / copy.tall}, speck{1.0f / tiny[0].wide, 1.0f / tiny[0].tall};
    pass(shrink.Get(), copy, tiny[0], {whole, grain, {1.0f / across, 1.0f / down}});
    pass(blur.Get(), tiny[0], tiny[1], {part, speck, {1.0f / across, 0}, sigma(across, behind.wide)});
    pass(blur.Get(), tiny[1], tiny[0], {part, speck, {0, 1.0f / down}, sigma(down, behind.tall)});
    context->OMSetRenderTargets(1, window.GetAddressOf(), nullptr);
}

void glass::draw(const Pen& pen, const Box& box, ImVec2 most, float radius, float shown, const Glass& glass) {
    auto low = pen.low(box), high = pen.high(box), window = ImGui::GetIO().DisplaySize;
    int left = std::max(0, int(low.x)), top = std::max(0, int(low.y));
    int wide = std::min(int(window.x), int(std::ceil(high.x))) - left, tall = std::min(int(window.y), int(std::ceil(high.y))) - top;
    if (wide <= 0 || tall <= 0) return;

    // A pixel to spare each way, for a box whose edges stand between pixels.
    int widest = std::max(wide, int(std::ceil(most.x * pen.scale)) + 1), tallest = std::max(tall, int(std::ceil(most.y * pen.scale)) + 1);
    if (widest != copy.wide || tallest != copy.tall) {
        copy = layer(widest, tallest, DXGI_FORMAT_R8G8B8A8_UNORM);
        // With eight bits the steps from one level to the next come out as squares, since the glass more than doubles every difference.
        for (auto& each : tiny) each = layer((widest + shrunk - 1) / shrunk, (tallest + shrunk - 1) / shrunk, DXGI_FORMAT_R16G16B16A16_FLOAT);
        blurred.clear();
    }
    across = (wide + shrunk - 1) / shrunk;
    down = (tall + shrunk - 1) / shrunk;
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

    Constants constants{{low.x, low.y, high.x - low.x, high.y - low.y}, {float(left), float(top), float(wide), float(tall)},
        {float(across) / tiny[0].wide, float(down) / tiny[0].tall}, {1.0f / tiny[0].wide, 1.0f / tiny[0].tall}, radius * pen.scale, glass.rich, glass.glow, shown};
    // A pixel more all round, since an edge between two pixels colours both. The shader leaves out what isn't the box.
    shader->draw(pen, box.inset(-1), glass.tint, &constants, ImTextureID(tiny[0].view.Get()));
}
