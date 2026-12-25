// The Windows side of the renderer, with no Windows types: which card to use, a device on it, and
// what the debug layers said. And where the shaders are.
#pragma once

#include "render/renderer.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace nvrhi {
class IDevice;
}

namespace orrery::render::direct3d {

// An open card, and NVRHI's device on it.
struct Device {
    Gpu gpu;
    std::shared_ptr<nvrhi::IDevice> nvrhi;
};


// Whether the card at an index traces rays.
using Traces = std::function<bool(size_t)>;


// Which of the cards open takes, as an index, or nothing when none will do. It asks traces about
// them from the best down and stops at the first yes. The software one counts when software or
// ORRERY_SOFTWARE=1 asks for it.
std::optional<size_t> choose(std::span<const Gpu> cards, bool software, Traces traces);


// The folder shaders are read from: the one ORRERY_SHADERS names, or else shaders beside the
// program.
std::filesystem::path shaders();


// Opens the chosen card. The errors are Renderer::open's.
Result<Device> open(bool software);


// Whether ORRERY_GRAPHICS_DEBUG=1 asks for the debug layer.
bool listening();


// What Direct3D's debug layer and NVRHI have said since the last call, warnings and worse. With the
// debug layer on it also reports what's still alive, so call it with every device closed.
std::vector<std::string> said();

} // namespace orrery::render::direct3d
