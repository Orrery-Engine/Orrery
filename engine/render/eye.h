// One eye's buffers, which surface.cpp fills, and what they're made of.
#pragma once

#include "core/id.h"

#include <nvrhi/nvrhi.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace orrery::render {

// What an eye's buffers are made of. A surface's colour is kept as sRGB, as darks lose steps when
// linear colour is kept in 8 bits. The finished picture isn't, so that no curve is put on its
// bytes.
constexpr nvrhi::Format colourFormat = nvrhi::Format::SRGBA8_UNORM;
constexpr nvrhi::Format normalFormat = nvrhi::Format::RGBA16_FLOAT;
constexpr nvrhi::Format objectFormat = nvrhi::Format::R32_UINT;
constexpr nvrhi::Format depthFormat = nvrhi::Format::D32;
constexpr nvrhi::Format pictureFormat = nvrhi::Format::RGBA8_UNORM;

// Samples a pixel of what outlined objects are drawn into.
constexpr uint32_t outlineSamples = 4;

// What shows where nothing is drawn, which is 13, 13, 15 in a picture's bytes.
inline const nvrhi::Color background(13 / 255.0f, 13 / 255.0f, 15 / 255.0f, 1);


// layer.slang's push constants.
struct LayerPush {
    float blank[4];
    uint32_t normal;
};


// One eye's buffers. They're made once, for one size.
struct Buffers {
    int width = 0, height = 0;
    nvrhi::TextureHandle colour, normal, object, depth, picture;
    nvrhi::StagingTextureHandle objectCopy, pictureCopy;
    nvrhi::FramebufferHandle surfaces, finished;
    nvrhi::BindingSetHandle layer; // what the pass that fills the picture reads

    // What outlined objects are drawn into, made the first time the eye is given an outline.
    nvrhi::TextureHandle marks, markDepth;
    nvrhi::FramebufferHandle marking;

    // The objects of the last frame drawn. The object buffer holds a place in this list, plus one.
    std::vector<Id> drawn;
};


// Makes an eye's buffers and records what leaves them blank. Nothing when the card can't.
std::unique_ptr<Buffers> allocate(nvrhi::IDevice& device,
                                  nvrhi::ICommandList& commands, // open, and left open
                                  nvrhi::IBindingLayout* layer,  // the layer pipeline's
                                  int width, int height);

} // namespace orrery::render
