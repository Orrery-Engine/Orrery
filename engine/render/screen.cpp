// A window's frames, from the swap chain direct3d.cpp makes.
#include "render/screen.h"

#include "render/eye.h"

namespace orrery::render {

// What's said when the card can't put a frame in the window.
static Error failed() {
    const char* advice = "The graphics card couldn't draw into the window. Restart the program, "
                         "or update its driver.";
    return {"notFound", "gpu", advice, "", ""};
}


Screen::Screen(nvrhi::IDevice& device, // the renderer's
               std::shared_ptr<direct3d::Chain> chain)
    : device(device), chain(std::move(chain)) {
    // Its own, as an eye is drawn on the renderer's list while this one is open.
    commands = device.createCommandList();
}


// The chain goes after this, with nothing of its left anywhere.
Screen::~Screen() { release(); }


Result<std::unique_ptr<Screen>> Screen::open(nvrhi::IDevice& device, void* window, // by its handle
                                             int width, int height) {
    auto chain = direct3d::chain(device, window, width, height);
    if (!chain.ok()) {
        return chain.error();
    }

    return std::unique_ptr<Screen>(new Screen(device, std::move(chain.value())));
}


// NVRHI holds what a command list used until it's collected, and ResizeBuffers fails while
// anything holds a buffer. So the card finishes first.
void Screen::release() {
    direct3d::finish(*chain);
    frames.clear();
    device.runGarbageCollection();
    width = 0;
    height = 0;
}


Result<Frame> Screen::begin(int wide, int high) {
    if (drawing) {
        return Error{"invalid", "window", "The last frame hasn't been presented.", "", ""};
    }

    if (wide != width || high != height) {
        release();
        if (!direct3d::resize(*chain, wide, high)) {
            return direct3d::removed(device).value_or(failed());
        }

        // A buffer is given to NVRHI as ready to present, and it puts it back that way when each
        // command list closes.
        auto description = nvrhi::TextureDesc()
                               .setWidth(wide)
                               .setHeight(high)
                               .setFormat(pictureFormat)
                               .setIsRenderTarget(true)
                               .enableAutomaticStateTracking(nvrhi::ResourceStates::Present)
                               .setDebugName("window");

        for (int index = 0; index < direct3d::swapBuffers; index++) {
            nvrhi::Object resource = direct3d::buffer(*chain, index);
            auto type = nvrhi::ObjectTypes::D3D12_Resource;
            auto texture = device.createHandleForNativeTexture(type, resource, description);
            nvrhi::FramebufferHandle frame;
            if (texture) {
                auto attached = nvrhi::FramebufferDesc().addColorAttachment(texture);
                frame = device.createFramebuffer(attached);
            }

            // Half made frames are no use, and the next begin makes them all again.
            if (!frame) {
                release();
                return direct3d::removed(device).value_or(failed());
            }
            frames.push_back(frame);
        }

        width = wide;
        height = high;
    }

    nvrhi::IFramebuffer* target = frames[size_t(direct3d::current(*chain))];

    commands->open();
    drawing = true;
    auto texture = target->getDesc().colorAttachments[0].texture;
    commands->clearTextureFloat(texture, nvrhi::AllSubresources, background);

    return Frame{commands, target, width, height};
}


Result<Ok> Screen::present() {
    if (!drawing) {
        return Error{"invalid", "window", "begin hasn't given this window a frame.", "", ""};
    }

    commands->close();
    device.executeCommandList(commands);
    drawing = false;

    bool shown = direct3d::present(*chain);
    device.runGarbageCollection();
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }
    if (!shown) {
        return failed();
    }

    return Ok{};
}

} // namespace orrery::render
