// The Windows side of the renderer, with no Windows types: which card to use, a device on it, a
// window's swap chain, and what the debug layers said. And where the shaders are.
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


// Which of the cards open takes, as an index, or notFound with path gpu when none will do. It asks
// traces about them from the best down and stops at the first yes. The software one counts when
// software or ORRERY_SOFTWARE=1 asks for it.
Result<size_t> choose(std::span<const Gpu> cards, bool software, Traces traces);


// The folder shaders are read from: the one ORRERY_SHADERS names, or else shaders beside the
// program.
std::filesystem::path shaders();


// Opens the chosen card. The errors are Renderer::open's.
Result<Device> open(bool software);


// The buffers a window's swap chain has: one on screen and one being drawn.
constexpr int swapBuffers = 2;


// One window's swap chain: its buffers, which take turns on screen.
struct Chain;


// A swap chain for a window, with buffers of this size in pixels. notFound with path window when
// Windows won't make one, as for a window that has one already. Before it goes, call finish and
// let go of every texture on its buffers.
Result<std::shared_ptr<Chain>> chain(nvrhi::IDevice& device, void* window, int width, int height);


// Waits until the card has done everything on the chain's queue, presents included.
void finish(Chain& chain);


// One of a chain's two buffers, as Direct3D's own resource. It's good until the next resize.
void* buffer(Chain& chain, int index);


// Which buffer the next frame is drawn into.
int current(const Chain& chain);


// Makes the buffers again at this size. It fails while anything holds one of the old ones.
bool resize(Chain& chain, int width, int height);


// When a show may return, from when the last one could, the seconds each takes up and the time now.
// It's one period after the last. A loop that has fallen behind makes up one period and no more.
double slot(double last, double period, double now);


// Puts the current buffer on screen, and waits until the chain can take another frame and the
// show's slot has come, which is about a refresh of the window's screen after the last one's.
bool present(Chain& chain);


// Nothing while the card is there. Once it's been reset or taken away, the error every call gives.
// NVRHI crashes opening a command list on a card that has gone, so ask before each piece of work.
std::optional<Error> removed(nvrhi::IDevice& device);


// Takes a renderer's card away, for a test, with Direct3D's own call for trying this. The software
// card is left to finish what it was given first.
void lose(Renderer& renderer);


// Whether Windows still has a window by this handle.
bool alive(void* window);


// How many swap chains there are. For a test, as nothing else shows one that's never let go.
int chains();


// Whether ORRERY_GRAPHICS_DEBUG=1 asks for the debug layer.
bool listening();


// What Direct3D's debug layer and NVRHI have said since the last call, warnings and worse. With the
// debug layer on it also reports what's still alive, so call it with every device closed.
std::vector<std::string> said();

} // namespace orrery::render::direct3d
