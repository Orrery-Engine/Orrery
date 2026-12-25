// One window the renderer shows in: its swap chain, its buffers as NVRHI's, and a command list.
#pragma once

#include "core/error.h"
#include "render/device.h"
#include "render/direct3d.h"

#include <nvrhi/nvrhi.h>

#include <memory>
#include <vector>

namespace orrery::render {

class Screen {
public:
    // A screen for the window with this handle, at this size. The device has to outlive it.
    static Result<std::unique_ptr<Screen>> open(nvrhi::IDevice& device, void* window, // its handle
                                                int width, int height);
    ~Screen();

    // The next frame at this size, cleared to the background, with the command list open.
    Result<Frame> begin(int width, int height);

    // Runs the command list, puts the frame on screen and waits.
    Result<Ok> present();

private:
    Screen(nvrhi::IDevice& device, std::shared_ptr<direct3d::Chain> chain);

    // Lets go of the chain's buffers, which a resize and the end both need.
    void release();

    nvrhi::IDevice& device;
    std::shared_ptr<direct3d::Chain> chain;
    nvrhi::CommandListHandle commands;
    std::vector<nvrhi::FramebufferHandle> frames; // one on each buffer of the chain
    int width = 0, height = 0;                    // of the frames, and 0 while there are none
    bool drawing = false;                         // between begin and present
};

} // namespace orrery::render
