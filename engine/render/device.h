// The renderer's device and its windows' frames, for editor/ui, which draws its panels with NVRHI.
#pragma once

#include "core/error.h"

namespace nvrhi {
class ICommandList;
class IDevice;
class IFramebuffer;
class ITexture;
} // namespace nvrhi

namespace orrery::window {
class Window;
} // namespace orrery::window

namespace orrery::render {

class Eye;
class Renderer;


// The device everything is drawn with.
nvrhi::IDevice& device(Renderer& renderer);


// The eye's finished picture, good until the eye is made again.
nvrhi::ITexture* picture(Eye& eye);


// A window's next frame, cleared to the background. list is open, and the window's own, so an eye
// can be drawn while it is. list and target are good until present, so keep neither.
struct Frame {
    nvrhi::ICommandList* list = nullptr;
    nvrhi::IFramebuffer* target = nullptr;
    int width = 0, height = 0;
};


// The window's next frame. busy for a window of no size, and invalid with path window when the
// last one hasn't been presented. Here and in present, a card that has been reset or taken away is
// notFound with path gpu.
Result<Frame> begin(Renderer& renderer, window::Window& window);


// Puts the frame begin gave on screen, and waits until the screen can take another.
Result<Ok> present(Renderer& renderer, window::Window& window);

} // namespace orrery::render
