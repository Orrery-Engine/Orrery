// The pipelines on a list. All are made ahead of the first frame, so that no frame waits for a
// compiler, and a draw asks for one by name.
#pragma once

#include "core/error.h"
#include "render/shader.h"

#include <nvrhi/nvrhi.h>

#include <string_view>
#include <vector>

namespace orrery::render {

// What a pipeline is made from and what it draws into. One with a depth format keeps the nearest,
// which has the greatest depth.
struct Listed {
    const char* name;
    const char* file;
    const char* vertex;
    const char* pixel;
    std::vector<nvrhi::Format> colours{nvrhi::Format::RGBA8_UNORM};
    nvrhi::Format depth = nvrhi::Format::UNKNOWN;
    std::vector<nvrhi::VertexAttributeDesc> attributes;
    std::vector<nvrhi::BindingLayoutItem> bindings;
    bool blended = false; // over what's there, by its alpha, which keeps its own
    uint32_t samples = 1; // a pixel of what it draws into
};


class Pipelines {
public:
    // A pipeline with what it was made from. The layout stays the same object through a reload, so
    // that a binding set made against it stays good.
    struct Made {
        Listed listed;
        nvrhi::BindingLayoutHandle layout;
        nvrhi::GraphicsPipelineHandle pipeline;
    };

    // The device has to outlive this.
    Pipelines(nvrhi::IDevice& device, Shaders shaders, std::vector<Listed> list);

    // Makes every pipeline on the list. Gives back the first failure. One whose shaders compile and
    // still can't be made into a pipeline is invalid, with the shader's file in path.
    Result<Ok> make();

    // Makes again the pipelines whose shaders have changed on disk, and gives back whether any had.
    // One that fails stays as it was. When several do, the error has the first one's code and path,
    // and everybody's words in detail.
    Result<bool> reload();

    // The pipeline of that name. Throws std::logic_error when it isn't on the list, as drawing with
    // one that wasn't made ahead is a programmer's mistake.
    const Made& find(std::string_view name) const;

private:
    Result<Ok> make(Made& made);

    nvrhi::IDevice& device;
    Shaders shaders;
    std::vector<Made> pipelines;
};

} // namespace orrery::render
