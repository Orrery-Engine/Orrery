// Lights an eye's surfaces into its picture.
#include "render/trace.h"

#include <cmath>

namespace orrery::render {
namespace {

// A sun as light.slang reads it, with the way to it in the camera's axes.
struct Beam {
    float toward[4];
    float lux[4];
};

} // namespace


Result<Ok> light(nvrhi::IDevice& device,
                 nvrhi::ICommandList& commands,                 // open, and left open
                 Scene& scene,                                  // for its suns
                 const Pipelines::Made& pipeline, Buffers& eye, // lit into its picture
                 const View& view, const Instances& placed) {
    Error full{"notFound", "gpu",
               "The graphics card couldn't make room to light the scene. Restart the program, or "
               "update its driver.",
               "", ""};
    if (!gather(device, commands, scene, placed)) {
        return full;
    }

    Lens camera = lens(view, eye.width, eye.height);

    std::vector<Beam> beams;
    for (const auto& [object, sun] : scene.suns) {
        Beam beam{};
        for (int axis = 0; axis < 3; axis++) {
            beam.toward[axis] = float(dot(camera.axes[axis], sun.toward));
        }
        beam.lux[0] = float(sun.lux.x);
        beam.lux[1] = float(sun.lux.y);
        beam.lux[2] = float(sun.lux.z);
        beams.push_back(beam);
    }

    auto suns = uint32_t(beams.size());
    // The card refuses a buffer with no size, so with no sun there's one that nothing reads.
    if (beams.empty()) {
        beams.push_back({});
    }

    if (beams.size() > scene.beamCapacity) {
        auto description = nvrhi::BufferDesc()
                               .setByteSize(beams.size() * sizeof(Beam))
                               .setStructStride(sizeof(Beam))
                               .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
                               .setDebugName("suns");
        auto buffer = device.createBuffer(description);
        if (!buffer) {
            return full;
        }

        scene.beams = buffer;
        scene.beamCapacity = beams.size();
    }
    commands.writeBuffer(scene.beams, beams.data(), beams.size() * sizeof(Beam));

    LightPush push{};
    for (int number = 0; number < 4; number++) {
        push.projection[number] = camera.projection[number];
    }
    for (int row = 0; row < 3; row++) {
        push.axes[row][0] = float(camera.axes[row].x);
        push.axes[row][1] = float(camera.axes[row].y);
        push.axes[row][2] = float(camera.axes[row].z);
    }
    push.blank[0] = background.r;
    push.blank[1] = background.g;
    push.blank[2] = background.b;
    push.blank[3] = background.a;
    push.size[0] = float(eye.width);
    push.size[1] = float(eye.height);
    // The exposure is EV100, and 1.2 is what a saturating sensor adds to it.
    push.exposure = float(1 / (1.2 * std::pow(2.0, view.exposure)));
    push.suns = suns;

    // Made for this frame, as the lists it names are made again whenever they grow. The command
    // list holds on to it until the card has finished.
    auto reads = nvrhi::BindingSetDesc()
                     .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(LightPush)))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(0, eye.colour))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(1, eye.normal))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(2, eye.depth))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(3, eye.object))
                     .addItem(nvrhi::BindingSetItem::RayTracingAccelStruct(4, scene.rays))
                     .addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(5, scene.beams));
    auto bound = device.createBindingSet(reads, pipeline.layout);
    if (!bound) {
        return full;
    }

    auto whole = eye.finished->getFramebufferInfo().getViewport();
    auto drawing = nvrhi::GraphicsState()
                       .setPipeline(pipeline.pipeline)
                       .setFramebuffer(eye.finished)
                       .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(whole))
                       .addBindingSet(bound);
    commands.setGraphicsState(drawing);
    commands.setPushConstants(&push, sizeof(push));
    commands.draw(nvrhi::DrawArguments().setVertexCount(3));

    return Ok{};
}

} // namespace orrery::render
