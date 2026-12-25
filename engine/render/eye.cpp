// Makes an eye's buffers.
#include "render/eye.h"

namespace orrery::render {

// A texture of the eye's size that's drawn into, then read by a shader or copied. A texture is
// cleared fastest, and without a warning, to the colour it was made with.
static nvrhi::TextureHandle target(nvrhi::IDevice& device,
                                   const Buffers& eye,   // for its size
                                   nvrhi::Format format, // of its pixels
                                   nvrhi::Color cleared, // and what they're cleared to
                                   nvrhi::ResourceStates state, const char* name) {
    auto description = nvrhi::TextureDesc()
                           .setWidth(eye.width)
                           .setHeight(eye.height)
                           .setFormat(format)
                           .setIsRenderTarget(true)
                           // A depth has to be typeless for a shader to read it.
                           .setIsTypeless(format == depthFormat)
                           .setClearValue(cleared)
                           .enableAutomaticStateTracking(state)
                           .setDebugName(name);
    return device.createTexture(description);
}


std::unique_ptr<Buffers> allocate(nvrhi::IDevice& device,
                                  nvrhi::ICommandList& commands, // open, and left open
                                  nvrhi::IBindingLayout* layer,  // the layer pipeline's
                                  int width, int height) {
    auto buffers = std::make_unique<Buffers>();
    Buffers& eye = *buffers;
    eye.width = width;
    eye.height = height;

    auto drawn = nvrhi::ResourceStates::RenderTarget;
    eye.colour = target(device, eye, colourFormat, nvrhi::Color(0), drawn, "colour");
    eye.normal = target(device, eye, normalFormat, nvrhi::Color(0), drawn, "normal");
    eye.object = target(device, eye, objectFormat, nvrhi::Color(0), drawn, "object");
    auto kept = nvrhi::ResourceStates::DepthWrite;
    eye.depth = target(device, eye, depthFormat, nvrhi::Color(0), kept, "depth");
    eye.picture = target(device, eye, pictureFormat, background, drawn, "picture");

    auto readable = nvrhi::CpuAccessMode::Read;
    if (eye.object && eye.picture) {
        eye.objectCopy = device.createStagingTexture(eye.object->getDesc(), readable);
        eye.pictureCopy = device.createStagingTexture(eye.picture->getDesc(), readable);
    }
    if (!eye.colour || !eye.normal || !eye.depth || !eye.objectCopy || !eye.pictureCopy) {
        return nullptr;
    }

    auto surfaces = nvrhi::FramebufferDesc()
                        .addColorAttachment(eye.colour)
                        .addColorAttachment(eye.normal)
                        .addColorAttachment(eye.object)
                        .setDepthAttachment(eye.depth);
    eye.surfaces = device.createFramebuffer(surfaces);
    auto finished = nvrhi::FramebufferDesc().addColorAttachment(eye.picture);
    eye.finished = device.createFramebuffer(finished);

    auto reads = nvrhi::BindingSetDesc()
                     .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(LayerPush)))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(0, eye.colour))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(1, eye.normal))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(2, eye.object));
    eye.layer = device.createBindingSet(reads, layer);
    if (!eye.surfaces || !eye.finished || !eye.layer) {
        return nullptr;
    }

    // Blank and with no object until it's drawn, whatever the card's memory held.
    commands.clearTextureFloat(eye.picture, nvrhi::AllSubresources, background);
    commands.clearTextureUInt(eye.object, nvrhi::AllSubresources, 0);

    return buffers;
}

} // namespace orrery::render
