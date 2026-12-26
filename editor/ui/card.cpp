// Pipelines, layers and draws for the editor's own shaders.
#include "ui/card.h"

#include "render/shader.h"

#include <algorithm>
#include <cstdint>

namespace orrery::ui {

Error card::unmade() {
    const char* detail = "The graphics card couldn't draw the editor. Restart the program, or "
                         "update its driver.";
    return {"notFound", "gpu", detail, "", ""};
}


nvrhi::BlendState::RenderTarget card::over() {
    return nvrhi::BlendState::RenderTarget()
        .enableBlend()
        .setSrcBlend(nvrhi::BlendFactor::SrcAlpha)
        .setDestBlend(nvrhi::BlendFactor::InvSrcAlpha)
        .setSrcBlendAlpha(nvrhi::BlendFactor::One)
        .setDestBlendAlpha(nvrhi::BlendFactor::InvSrcAlpha);
}


Result<card::Made> card::make(nvrhi::IDevice& device, render::Shaders& shaders, const Recipe& recipe) {
    auto vertexCode = shaders.find(recipe.file, recipe.vertex);
    if (!vertexCode.ok()) {
        return vertexCode.error();
    }
    auto pixelCode = shaders.find(recipe.file, recipe.pixel);
    if (!pixelCode.ok()) {
        return pixelCode.error();
    }

    auto load = [&](nvrhi::ShaderType type, const std::vector<uint8_t>& code) {
        auto description = nvrhi::ShaderDesc().setShaderType(type).setDebugName(recipe.file);
        return device.createShader(description, code.data(), code.size());
    };
    auto vertex = load(nvrhi::ShaderType::Vertex, vertexCode.value());
    auto pixel = load(nvrhi::ShaderType::Pixel, pixelCode.value());

    auto reads = nvrhi::BindingLayoutDesc().setVisibility(nvrhi::ShaderType::All);
    for (const auto& binding : recipe.bindings) {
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
    state.blendState.setRenderTarget(0, recipe.blend);

    auto description = nvrhi::GraphicsPipelineDesc()
                           .setPrimType(recipe.shape)
                           .setVertexShader(vertex)
                           .setPixelShader(pixel)
                           .setRenderState(state)
                           .addBindingLayout(made.layout);
    if (!recipe.corner.empty()) {
        auto count = uint32_t(recipe.corner.size());
        auto layout = device.createInputLayout(recipe.corner.data(), count);
        if (!layout) {
            return unmade();
        }
        description.setInputLayout(layout);
    }

    auto into = nvrhi::FramebufferInfo().addColorFormat(recipe.into);
    made.pipeline = device.createGraphicsPipeline(description, into);
    if (!made.pipeline) {
        return unmade();
    }

    return made;
}


std::optional<card::Layer> card::layer(nvrhi::IDevice& device, int width, int height, nvrhi::Format kind, const char* name) {
    // Black and solid, so that's how whatever nobody draws on comes out.
    auto description = nvrhi::TextureDesc()
                           .setWidth(uint32_t(width))
                           .setHeight(uint32_t(height))
                           .setFormat(kind)
                           .setIsRenderTarget(true)
                           .setClearValue(nvrhi::Color(0, 0, 0, 1))
                           .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
                           .setDebugName(name);

    Layer made{width, height, device.createTexture(description)};
    if (!made.texture) {
        return std::nullopt;
    }

    auto drawn = nvrhi::FramebufferDesc().addColorAttachment(made.texture);
    made.frame = device.createFramebuffer(drawn);
    if (!made.frame) {
        return std::nullopt;
    }

    return made;
}


const card::Stage& card::stage() { return *static_cast<const Stage*>(ImGui::GetPlatformIO().Renderer_RenderState); }


nvrhi::BindingSetHandle card::reads(nvrhi::IDevice& device, const Made& made, const Layer& layer, nvrhi::ISampler* sampler, size_t bytes) {
    auto items = nvrhi::BindingSetDesc()
                     .addItem(nvrhi::BindingSetItem::PushConstants(0, uint32_t(bytes)))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(0, layer.texture))
                     .addItem(nvrhi::BindingSetItem::Sampler(0, sampler));
    return device.createBindingSet(items, made.layout);
}


nvrhi::Rect card::clip(const ImVec4& box, const Layer& picture) {
    return {
        std::clamp(int(box.x), 0, picture.width),
        std::clamp(int(box.z), 0, picture.width),
        std::clamp(int(box.y), 0, picture.height),
        std::clamp(int(box.w), 0, picture.height),
    };
}


nvrhi::ViewportState card::view(const Layer& layer, const nvrhi::Rect& part) {
    nvrhi::Viewport whole(float(layer.width), float(layer.height));

    return nvrhi::ViewportState().addViewport(whole).addScissorRect(part);
}


void card::draw(nvrhi::ICommandList& commands, const Made& made, nvrhi::IBindingSet* reads, const Layer& into,
                const nvrhi::ViewportState& view, uint32_t corners, const void* push, size_t bytes) {
    const nvrhi::Rect& part = view.scissorRects[0];
    if (part.width() <= 0 || part.height() <= 0) {
        return;
    }

    auto state = nvrhi::GraphicsState().setPipeline(made.pipeline).setFramebuffer(into.frame).setViewport(view).addBindingSet(reads);
    commands.setGraphicsState(state);
    commands.setPushConstants(push, bytes);
    commands.draw(nvrhi::DrawArguments().setVertexCount(corners));
}

} // namespace orrery::ui
