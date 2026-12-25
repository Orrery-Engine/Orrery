// Makes the pipelines on a list, and makes them again when their shaders change.
#include "render/pipeline.h"

#include <algorithm>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace orrery::render {

// What's said when the card gives back nothing for a shader, as a lost card does.
static Error unusable(const char* file) {
    auto advice = std::format("The graphics card couldn't use the shader {}. Restart the program, "
                              "or update its driver.",
                              file);
    return {"notFound", "gpu", advice, "", ""};
}


Pipelines::Pipelines(nvrhi::IDevice& device, Shaders shaders, std::vector<Listed> list)
    // Moved, as Slang's session and what has been read go with the shaders.
    : device(device), shaders(std::move(shaders)) {
    for (auto& listed : list) {
        pipelines.push_back({std::move(listed)});
    }
}


// Makes one pipeline. make and reload both do it here, on one thread, as NVRHI keeps the root
// signatures that pipelines share in a cache with no lock.
Result<Ok> Pipelines::make(Made& made) {
    const Listed& listed = made.listed;

    // Both are asked for before either answer is looked at. Shaders notes what it read for each
    // entry point, so one left unasked would stay stale and be compiled again at every reload.
    auto vertexCode = shaders.find(listed.file, listed.vertex);
    auto pixelCode = shaders.find(listed.file, listed.pixel);
    if (!vertexCode.ok()) {
        return vertexCode.error();
    }
    if (!pixelCode.ok()) {
        return pixelCode.error();
    }

    auto load = [&](nvrhi::ShaderType type, const std::vector<uint8_t>& code) {
        auto description = nvrhi::ShaderDesc().setShaderType(type).setDebugName(listed.file);
        return device.createShader(description, code.data(), code.size());
    };
    auto vertex = load(nvrhi::ShaderType::Vertex, vertexCode.value());
    auto pixel = load(nvrhi::ShaderType::Pixel, pixelCode.value());
    if (!vertex || !pixel) {
        return unusable(listed.file);
    }

    auto description = nvrhi::GraphicsPipelineDesc().setVertexShader(vertex).setPixelShader(pixel);

    if (!listed.attributes.empty()) {
        auto count = uint32_t(listed.attributes.size());
        auto layout = device.createInputLayout(listed.attributes.data(), count);
        if (!layout) {
            return unusable(listed.file);
        }
        description.setInputLayout(layout);
    }

    if (!listed.bindings.empty()) {
        if (!made.layout) {
            auto wanted = nvrhi::BindingLayoutDesc().setVisibility(nvrhi::ShaderType::All);
            for (const auto& item : listed.bindings) {
                wanted.addItem(item);
            }
            made.layout = device.createBindingLayout(wanted);
        }
        if (!made.layout) {
            return unusable(listed.file);
        }
        description.addBindingLayout(made.layout);
    }

    nvrhi::RenderState state;
    // A mirrored object's triangles wind the other way round, so neither side is culled.
    state.rasterState.setCullNone();

    auto target = nvrhi::FramebufferInfo();
    for (auto format : listed.colours) {
        target.addColorFormat(format);
    }

    if (listed.depth == nvrhi::Format::UNKNOWN) {
        state.depthStencilState.disableDepthTest().disableDepthWrite();
    } else {
        target.setDepthFormat(listed.depth);
        state.depthStencilState.setDepthFunc(nvrhi::ComparisonFunc::Greater);
    }
    description.setRenderState(state);

    auto pipeline = device.createGraphicsPipeline(description, target);
    if (!pipeline) {
        return unusable(listed.file);
    }

    made.pipeline = std::move(pipeline);
    return Ok{};
}


Result<Ok> Pipelines::make() {
    for (auto& made : pipelines) {
        auto outcome = make(made);
        if (!outcome.ok()) {
            return outcome.error();
        }
    }

    return Ok{};
}


// A pipeline that fails is left as it was, and the others still get their turn. The first failure
// is the one given back.
Result<bool> Pipelines::reload() {
    auto changed = shaders.stale();
    std::optional<Error> failed;

    for (auto& made : pipelines) {
        if (std::ranges::find(changed, made.listed.file) == changed.end()) {
            continue;
        }

        auto outcome = make(made);
        if (!outcome.ok() && !failed) {
            failed = outcome.error();
        }
    }

    if (failed) {
        return *failed;
    }

    return !changed.empty();
}


const Pipelines::Made& Pipelines::find(std::string_view name) const {
    for (const auto& made : pipelines) {
        if (made.listed.name == name) {
            return made;
        }
    }

    throw std::logic_error("No pipeline on the list is called " + std::string(name));
}

} // namespace orrery::render
