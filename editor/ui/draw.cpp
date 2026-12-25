// Dear ImGui's lists drawn with NVRHI.
#include "ui/draw.h"

#include "render/device.h"
#include "render/direct3d.h"
#include "render/shader.h"

#include <nvrhi/nvrhi.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace orrery::ui {

using render::direct3d::removed;

// The picture's format and the window's. It isn't an sRGB one, so colours are mixed as they're
// written. With an sRGB one the weight of every letter changes.
constexpr nvrhi::Format format = nvrhi::Format::RGBA8_UNORM;
constexpr int channels = 4; // bytes in one of its pixels

// How much is added to half a pixel before it's rounded, in pixels. A third of a pixel added on can
// leave a half a hair short of one.
constexpr float slack = 1 / 64.0f;

// The least time Dear ImGui takes a frame to last, in seconds. It refuses none at all.
constexpr float shortest = 0.0001f;

// The file both pipelines come from.
constexpr const char* shader = "panel.slang";


float Pen::hair() const { return std::max(1.0f, std::floor(scale)) / scale; }


float Pen::snap(float at) const { return std::floor(at * scale + 0.5f + slack); }


void Pen::fill(const Box& box, float radius, ImU32 colour) const {
    ImVec2 low{snap(box.x), snap(box.y)};
    ImVec2 high{snap(box.right()), snap(box.bottom())};

    list->AddRectFilled(low, high, colour, radius * scale);
}


// panel.slang's push constants.
struct Push {
    float reach[2];
};


// A pipeline and the layout of what it reads.
struct Made {
    nvrhi::BindingLayoutHandle layout;
    nvrhi::GraphicsPipelineHandle pipeline;
};


// A texture that Dear ImGui asked for, and what a pipeline reads it through.
struct Held {
    nvrhi::TextureHandle texture;
    nvrhi::BindingSetHandle reads;
};


// The picture a frame is drawn in, made again when the size changes.
struct Target {
    int width = 0, height = 0;
    nvrhi::TextureHandle texture;
    nvrhi::FramebufferHandle frame;
    nvrhi::BindingSetHandle reads; // for the pipeline that puts it in a window
};


struct Drawing::Inside {
    render::Renderer& renderer;
    nvrhi::IDevice& device;

    Made panel; // draws the lists
    Made whole; // puts the picture in a window
    nvrhi::SamplerHandle sampler;
    nvrhi::CommandListHandle commands;

    nvrhi::BufferHandle corners, indices;
    std::map<ImTextureID, Held> textures;
    Target target;

    bool fit(int width, int height);
    bool create(ImTextureData& wanted);
    bool update(ImTextureData& wanted);
    bool answer(ImTextureData& wanted);
    bool upload(const ImDrawData& lists);
    bool record(const ImDrawData& lists);
};


// What's said when the card can't make something that drawing needs.
static Error unmade() {
    const char* detail = "The graphics card couldn't draw the editor. Restart the program, or "
                         "update its driver.";
    return {"notFound", "gpu", detail, "", ""};
}


// How the letters and shapes are laid over what's there. The picture itself stays solid.
static nvrhi::BlendState::RenderTarget over() {
    return nvrhi::BlendState::RenderTarget()
        .enableBlend()
        .setSrcBlend(nvrhi::BlendFactor::SrcAlpha)
        .setDestBlend(nvrhi::BlendFactor::InvSrcAlpha)
        .setSrcBlendAlpha(nvrhi::BlendFactor::One)
        .setDestBlendAlpha(nvrhi::BlendFactor::InvSrcAlpha);
}


// What a corner in Dear ImGui's list is made of.
static std::vector<nvrhi::VertexAttributeDesc> attributes() {
    auto attribute = [](const char* name, nvrhi::Format kind, size_t offset) {
        return nvrhi::VertexAttributeDesc()
            .setName(name)
            .setFormat(kind)
            .setOffset(uint32_t(offset))
            .setElementStride(sizeof(ImDrawVert));
    };

    return {
        attribute("POSITION", nvrhi::Format::RG32_FLOAT, offsetof(ImDrawVert, pos)),
        attribute("TEXCOORD", nvrhi::Format::RG32_FLOAT, offsetof(ImDrawVert, uv)),
        attribute("COLOR", nvrhi::Format::RGBA8_UNORM, offsetof(ImDrawVert, col)),
    };
}


// Makes a pipeline from two entry points of panel.slang. render::Pipelines has a list like this one
// and can't blend.
static Result<Made> make(
    nvrhi::IDevice& device,
    render::Shaders& shaders,
    const char* vertexEntry,
    const char* pixelEntry,
    const std::vector<nvrhi::VertexAttributeDesc>& corner, // none when it makes up its own
    const std::vector<nvrhi::BindingLayoutItem>& bindings,
    const nvrhi::BlendState::RenderTarget& blend
) {
    auto vertexCode = shaders.find(shader, vertexEntry);
    if (!vertexCode.ok()) {
        return vertexCode.error();
    }
    auto pixelCode = shaders.find(shader, pixelEntry);
    if (!pixelCode.ok()) {
        return pixelCode.error();
    }

    auto load = [&](nvrhi::ShaderType type, const std::vector<uint8_t>& code) {
        auto description = nvrhi::ShaderDesc().setShaderType(type).setDebugName(shader);
        return device.createShader(description, code.data(), code.size());
    };
    auto vertex = load(nvrhi::ShaderType::Vertex, vertexCode.value());
    auto pixel = load(nvrhi::ShaderType::Pixel, pixelCode.value());

    auto reads = nvrhi::BindingLayoutDesc().setVisibility(nvrhi::ShaderType::All);
    for (const auto& binding : bindings) {
        reads.addItem(binding);
    }

    Made made;
    made.layout = device.createBindingLayout(reads);
    if (!vertex || !pixel || !made.layout) {
        return unmade();
    }

    // A list's shapes wind either way round, so neither side is left out.
    nvrhi::RenderState state;
    state.rasterState.setCullNone().enableScissor();
    state.depthStencilState.disableDepthTest().disableDepthWrite();
    state.blendState.setRenderTarget(0, blend);

    auto description = nvrhi::GraphicsPipelineDesc()
                           .setVertexShader(vertex)
                           .setPixelShader(pixel)
                           .setRenderState(state)
                           .addBindingLayout(made.layout);
    if (!corner.empty()) {
        auto layout = device.createInputLayout(corner.data(), uint32_t(corner.size()));
        if (!layout) {
            return unmade();
        }
        description.setInputLayout(layout);
    }

    made.pipeline = device.createGraphicsPipeline(description,
                                                  nvrhi::FramebufferInfo().addColorFormat(format));
    if (!made.pipeline) {
        return unmade();
    }

    return made;
}


Result<std::unique_ptr<Drawing>> Drawing::open(render::Renderer& renderer, Cache& cache) {
    nvrhi::IDevice& device = render::device(renderer);
    if (auto gone = removed(device)) {
        return *gone;
    }

    render::Shaders shaders(render::direct3d::shaders(), cache);

    auto panel = make(device, shaders, "vertex", "pixel", attributes(),
                      {
                          nvrhi::BindingLayoutItem::PushConstants(0, sizeof(Push)),
                          nvrhi::BindingLayoutItem::Texture_SRV(0),
                          nvrhi::BindingLayoutItem::Sampler(0),
                      },
                      over());
    if (!panel.ok()) {
        return removed(device).value_or(panel.error());
    }

    auto whole = make(device, shaders, "whole", "shown", {},
                      {nvrhi::BindingLayoutItem::Texture_SRV(0)}, {});
    if (!whole.ok()) {
        return removed(device).value_or(whole.error());
    }

    // Dear ImGui draws the soft edge of a thin line from its texture, which needs the smoothing.
    // Letters lie on whole pixels and come out as they are.
    auto smooth = nvrhi::SamplerDesc().setAllFilters(true).setAllAddressModes(
        nvrhi::SamplerAddressMode::Clamp);
    auto sampler = device.createSampler(smooth);
    auto commands = device.createCommandList();
    if (!sampler || !commands) {
        return removed(device).value_or(unmade());
    }

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendRendererName = "orrery";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;

    auto inside = std::unique_ptr<Inside>(new Inside{renderer, device, panel.value(), whole.value(),
                                                     sampler, commands});
    return std::unique_ptr<Drawing>(new Drawing(std::move(inside)));
}


Drawing::Drawing(std::unique_ptr<Inside> inside) : inside(std::move(inside)) {}


Drawing::~Drawing() {
    // Dear ImGui has to hear that its textures have gone before it goes itself.
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        texture->SetTexID(ImTextureID_Invalid);
        texture->SetStatus(ImTextureStatus_Destroyed);
    }
    ImGui::DestroyContext();

    // The card may still be drawing with what's about to be let go.
    inside->device.waitForIdle();
}


ImDrawList& Drawing::begin(int width, int height, double seconds) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = {float(width), float(height)};
    io.DeltaTime = std::max(float(seconds), shortest);
    ImGui::NewFrame();

    // One window of Dear ImGui's over the whole of ours, showing nothing of its own.
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("frame", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);

    return *ImGui::GetWindowDrawList();
}


// Makes the picture this size, unless it is already. Gives back whether there is one.
bool Drawing::Inside::fit(int width, int height) {
    if (target.width == width && target.height == height) {
        return true;
    }

    // The picture is solid, so whatever nobody draws on comes out black.
    auto description = nvrhi::TextureDesc()
                           .setWidth(uint32_t(width))
                           .setHeight(uint32_t(height))
                           .setFormat(format)
                           .setIsRenderTarget(true)
                           .setClearValue(nvrhi::Color(0, 0, 0, 1))
                           .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
                           .setDebugName("editor");

    Target made{width, height, device.createTexture(description)};
    if (!made.texture) {
        return false;
    }

    auto drawn = nvrhi::FramebufferDesc().addColorAttachment(made.texture);
    made.frame = device.createFramebuffer(drawn);
    auto item = nvrhi::BindingSetItem::Texture_SRV(0, made.texture);
    auto reads = nvrhi::BindingSetDesc().addItem(item);
    made.reads = device.createBindingSet(reads, whole.layout);
    if (!made.frame || !made.reads) {
        return false;
    }

    target = std::move(made);
    return true;
}


// A texture of Dear ImGui's as we make it.
static nvrhi::TextureDesc description(int width, int height) {
    return nvrhi::TextureDesc()
        .setWidth(uint32_t(width))
        .setHeight(uint32_t(height))
        .setFormat(format)
        .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
        .setDebugName("letters");
}


// Makes a texture that Dear ImGui wants, with all it holds so far.
bool Drawing::Inside::create(ImTextureData& wanted) {
    Held held{device.createTexture(description(wanted.Width, wanted.Height))};
    if (!held.texture) {
        return false;
    }

    auto reads = nvrhi::BindingSetDesc()
                     .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(Push)))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(0, held.texture))
                     .addItem(nvrhi::BindingSetItem::Sampler(0, sampler));
    held.reads = device.createBindingSet(reads, panel.layout);
    if (!held.reads) {
        return false;
    }

    commands->writeTexture(held.texture, 0, 0, wanted.GetPixels(), size_t(wanted.GetPitch()));

    auto name = ImTextureID(reinterpret_cast<uintptr_t>(held.texture.Get()));
    textures[name] = std::move(held);
    wanted.SetTexID(name);
    wanted.SetStatus(ImTextureStatus_OK);
    return true;
}


// Copies the part of a texture that has new letters in it. NVRHI only writes a texture whole, and
// the letters' can be several megabytes, so the part goes by way of a small one.
bool Drawing::Inside::update(ImTextureData& wanted) {
    ImTextureRect part = wanted.UpdateRect;
    auto carrier = device.createTexture(description(part.w, part.h));
    if (!carrier) {
        return false;
    }

    commands->writeTexture(carrier, 0, 0, wanted.GetPixelsAt(part.x, part.y),
                           size_t(wanted.GetPitch()));

    auto from = nvrhi::TextureSlice().setWidth(part.w).setHeight(part.h);
    auto to = nvrhi::TextureSlice(from).setOrigin(part.x, part.y);
    commands->copyTexture(textures.at(wanted.GetTexID()).texture, to, carrier, from);

    wanted.SetStatus(ImTextureStatus_OK);
    return true;
}


// Does what Dear ImGui asks for one of its textures. Gives back whether the card could.
bool Drawing::Inside::answer(ImTextureData& wanted) {
    switch (wanted.Status) {
    case ImTextureStatus_WantCreate:
        return create(wanted);

    case ImTextureStatus_WantUpdates:
        return update(wanted);

    case ImTextureStatus_WantDestroy:
        // This frame's list may still use it. The card's own use is NVRHI's to wait for.
        if (wanted.UnusedFrames > 0) {
            textures.erase(wanted.GetTexID());
            wanted.SetTexID(ImTextureID_Invalid);
            wanted.SetStatus(ImTextureStatus_Destroyed);
        }
        return true;

    case ImTextureStatus_OK:
    case ImTextureStatus_Destroyed:
        break;
    }

    return true;
}


// Makes a buffer that holds this many bytes, unless it does already. Gives back whether it does.
static bool grow(nvrhi::IDevice& device, nvrhi::BufferHandle& buffer, size_t bytes, bool indices) {
    if (buffer && buffer->getDesc().byteSize >= bytes) {
        return true;
    }

    auto state = indices ? nvrhi::ResourceStates::IndexBuffer : nvrhi::ResourceStates::VertexBuffer;
    // Twice what's needed, so that a list growing by a line at a time doesn't make one each frame.
    auto description = nvrhi::BufferDesc()
                           .setByteSize(bytes * 2)
                           .setIsIndexBuffer(indices)
                           .setIsVertexBuffer(!indices)
                           .enableAutomaticStateTracking(state)
                           .setDebugName(indices ? "indices" : "corners");
    buffer = device.createBuffer(description);
    return buffer != nullptr;
}


// Copies every list's corners and indices to the card, one list after another.
bool Drawing::Inside::upload(const ImDrawData& lists) {
    if (!grow(device, corners, size_t(lists.TotalVtxCount) * sizeof(ImDrawVert), false) ||
        !grow(device, indices, size_t(lists.TotalIdxCount) * sizeof(ImDrawIdx), true)) {
        return false;
    }

    uint64_t corner = 0;
    uint64_t index = 0;

    for (const ImDrawList* list : lists.CmdLists) {
        auto cornerBytes = size_t(list->VtxBuffer.size_in_bytes());
        auto indexBytes = size_t(list->IdxBuffer.size_in_bytes());

        // Dear ImGui keeps a list for a window with nothing in it.
        if (indexBytes > 0) {
            commands->writeBuffer(corners, list->VtxBuffer.Data, cornerBytes, corner);
            commands->writeBuffer(indices, list->IdxBuffer.Data, indexBytes, index);
        }
        corner += cornerBytes;
        index += indexBytes;
    }

    return true;
}


// The part of the picture that a command may draw in.
static nvrhi::Rect clip(const ImVec4& box, int width, int height) {
    return {
        std::clamp(int(box.x), 0, width),
        std::clamp(int(box.z), 0, width),
        std::clamp(int(box.y), 0, height),
        std::clamp(int(box.w), 0, height),
    };
}


// Puts a frame on the command list. Gives back whether the card could make all it needs.
bool Drawing::Inside::record(const ImDrawData& lists) {
    for (ImTextureData* texture : *lists.Textures) {
        if (!answer(*texture)) {
            return false;
        }
    }

    commands->clearTextureFloat(target.texture, nvrhi::AllSubresources, nvrhi::Color(0, 0, 0, 1));
    if (lists.TotalIdxCount == 0) {
        return true;
    }
    if (!upload(lists)) {
        return false;
    }

    static_assert(sizeof(ImDrawIdx) == 2);
    auto viewport = nvrhi::Viewport(float(target.width), float(target.height));
    Push push{{2.0f / target.width, 2.0f / target.height}};
    uint32_t corner = 0;
    uint32_t index = 0;

    for (const ImDrawList* list : lists.CmdLists) {
        for (const ImDrawCmd& command : list->CmdBuffer) {
            auto part = clip(command.ClipRect, target.width, target.height);
            if (command.ElemCount == 0 || part.width() <= 0 || part.height() <= 0) {
                continue;
            }

            auto state =
                nvrhi::GraphicsState()
                    .setPipeline(panel.pipeline)
                    .setFramebuffer(target.frame)
                    .setViewport(nvrhi::ViewportState().addViewport(viewport).addScissorRect(part))
                    .addBindingSet(textures.at(command.GetTexID()).reads)
                    .addVertexBuffer(nvrhi::VertexBufferBinding().setBuffer(corners))
                    .setIndexBuffer(nvrhi::IndexBufferBinding().setBuffer(indices).setFormat(
                        nvrhi::Format::R16_UINT));
            commands->setGraphicsState(state);

            // A new state drops them, so they're given again each time.
            commands->setPushConstants(&push, sizeof(push));
            commands->drawIndexed(nvrhi::DrawArguments()
                                      .setVertexCount(command.ElemCount)
                                      .setStartIndexLocation(index + command.IdxOffset)
                                      .setStartVertexLocation(corner + command.VtxOffset));
        }

        corner += uint32_t(list->VtxBuffer.Size);
        index += uint32_t(list->IdxBuffer.Size);
    }

    return true;
}


Result<Ok> Drawing::finish() {
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::Render();

    nvrhi::IDevice& device = inside->device;
    if (auto gone = removed(device)) {
        return *gone;
    }

    const ImDrawData& lists = *ImGui::GetDrawData();
    if (!inside->fit(int(lists.DisplaySize.x), int(lists.DisplaySize.y))) {
        return removed(device).value_or(unmade());
    }

    inside->commands->open();
    bool recorded = inside->record(lists);
    inside->commands->close();
    device.executeCommandList(inside->commands);
    device.runGarbageCollection();

    if (auto gone = removed(device)) {
        return *gone;
    }
    if (!recorded) {
        return unmade();
    }

    return Ok{};
}


Result<Ok> Drawing::show(window::Window& window) {
    auto frame = render::begin(inside->renderer, window);
    if (!frame.ok()) {
        return frame.error();
    }

    auto size = nvrhi::Viewport(float(frame.value().width), float(frame.value().height));
    auto state = nvrhi::GraphicsState()
                     .setPipeline(inside->whole.pipeline)
                     .setFramebuffer(frame.value().target)
                     .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(size))
                     .addBindingSet(inside->target.reads);
    frame.value().list->setGraphicsState(state);
    frame.value().list->draw(nvrhi::DrawArguments().setVertexCount(3));

    return render::present(inside->renderer, window);
}


Result<Picture> Drawing::read() {
    nvrhi::IDevice& device = inside->device;
    if (auto gone = removed(device)) {
        return *gone;
    }

    nvrhi::ITexture* picture = inside->target.texture;
    auto readable = nvrhi::CpuAccessMode::Read;
    auto copy = device.createStagingTexture(picture->getDesc(), readable);
    if (!copy) {
        return removed(device).value_or(unmade());
    }

    inside->commands->open();
    inside->commands->copyTexture(copy, nvrhi::TextureSlice(), picture, nvrhi::TextureSlice());
    inside->commands->close();
    device.executeCommandList(inside->commands);

    // Waits for the card to finish the copy.
    size_t pitch = 0;
    void* mapped = device.mapStagingTexture(copy, nvrhi::TextureSlice(), readable, &pitch);
    if (!mapped) {
        return removed(device).value_or(unmade());
    }

    Picture taken{inside->target.width, inside->target.height};
    size_t row = size_t(taken.width) * channels;
    taken.pixels.resize(row * size_t(taken.height));

    // The card pads each row out, so they're copied one at a time.
    auto start = static_cast<const uint8_t*>(mapped);
    for (size_t line = 0; line < size_t(taken.height); line++) {
        std::memcpy(&taken.pixels[line * row], start + line * pitch, row);
    }

    device.unmapStagingTexture(copy);
    device.runGarbageCollection();

    // A card that went during the copy can have left anything in it.
    if (auto gone = removed(device)) {
        return *gone;
    }

    return taken;
}

} // namespace orrery::ui
