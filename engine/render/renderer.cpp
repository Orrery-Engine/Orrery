// The renderer's face. What it asks of Windows is in direct3d.cpp.
#include "render/renderer.h"

#include "render/direct3d.h"

#include <utility>

namespace orrery::render {

struct Renderer::Inside {
    direct3d::Device device;
};


// Opens a renderer on the card direct3d chooses.
Result<std::unique_ptr<Renderer>> Renderer::open(bool software) {
    auto device = direct3d::open(software);
    if (!device.ok()) {
        return device.error();
    }

    auto inside = std::make_unique<Inside>(std::move(device.value()));
    return std::unique_ptr<Renderer>(new Renderer(std::move(inside)));
}


Renderer::Renderer(std::unique_ptr<Inside> inside) : inside(std::move(inside)) {}


Renderer::~Renderer() = default;


// The card this renderer is open on.
const Gpu& Renderer::gpu() const { return inside->device.gpu; }

} // namespace orrery::render
