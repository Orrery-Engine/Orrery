// Draws an overlay's strokes over an eye's picture.
#include "render/scene.h"

#include <algorithm>
#include <array>
#include <optional>

namespace orrery::render {
namespace {

// A stroke as overlay.slang reads it. ends holds two points in pixels from the top left, and depths
// has the depth at each of them.
struct Segment {
    float ends[4];
    float colour[4];
    float depths[2];
    float width;
    uint32_t through;
};

} // namespace


// The part of a stroke the camera sees. Nothing when it sees none of it. It's worked out in
// doubles, as place in surface.cpp does, and made floats last.
static std::optional<Segment> cut(const Overlay::Stroke& stroke,        // in the world
                                  const Lens& camera, const View& view, // what sees it
                                  int width, int height) {              // of the picture, in pixels
    auto turned = [&](Vec3 point) {
        Vec3 way = point - camera.position;
        return Vec3{dot(camera.axes[0], way), dot(camera.axes[1], way), dot(camera.axes[2], way)};
    };
    Vec3 from = turned(stroke.from);
    Vec3 to = turned(stroke.to);

    // How far inside each side of what the camera sees a point is, which is under 0 outside it. The
    // four sides of the picture are moved out so that the stroke's own width isn't cut off.
    double reach = stroke.width / 2 + 1;
    double wide = 1 + 2 * reach / width;
    double tall = 1 + 2 * reach / height;
    auto inside = [&](Vec3 point) {
        double ahead = -point.z;
        double across = point.x * camera.projection[0];
        double up = point.y * camera.projection[1];

        return std::array{ahead - view.nearest,  view.farthest - ahead, ahead * wide - across,
                          ahead * wide + across, ahead * tall - up,     ahead * tall + up};
    };

    // Cut before any division by the distance, which turns a point behind the camera round to the
    // front.
    auto atFrom = inside(from);
    auto atTo = inside(to);
    double enter = 0;
    double leave = 1;
    for (size_t side = 0; side < atFrom.size(); side++) {
        double first = atFrom[side];
        double last = atTo[side];
        if (first < 0 && last < 0) {
            return std::nullopt;
        }
        if (first < 0) {
            enter = std::max(enter, first / (first - last));
        } else if (last < 0) {
            leave = std::min(leave, first / (first - last));
        }
    }
    if (enter > leave) {
        return std::nullopt;
    }

    Segment segment{};
    const Vec3 ends[2]{from + (to - from) * enter, from + (to - from) * leave};
    for (int end = 0; end < 2; end++) {
        double ahead = -ends[end].z;
        double across = ends[end].x * camera.projection[0] / ahead;
        double up = ends[end].y * camera.projection[1] / ahead;

        segment.ends[2 * end] = float((across + 1) * width / 2);
        segment.ends[2 * end + 1] = float((1 - up) * height / 2);
        segment.depths[end] = float(camera.projection[3] / ahead - camera.projection[2]);
    }

    segment.colour[0] = stroke.colour.red;
    segment.colour[1] = stroke.colour.green;
    segment.colour[2] = stroke.colour.blue;
    segment.colour[3] = stroke.colour.alpha;
    segment.width = float(stroke.width);
    segment.through = stroke.through;

    return segment;
}


Result<Ok> strokes(nvrhi::IDevice& device,
                   nvrhi::ICommandList& commands,                 // open, and left open
                   Scene& scene,                                  // for its buffer of strokes
                   const Pipelines::Made& pipeline, Buffers& eye, // drawn over its picture
                   const View& view, std::span<const Overlay::Stroke> drawn) {
    Error full{"notFound", "gpu",
               "The graphics card couldn't make room to draw the lines. Restart the program, or "
               "update its driver.",
               "", ""};

    Lens camera = lens(view, eye.width, eye.height);

    std::vector<Segment> segments;
    for (const auto& stroke : drawn) {
        if (auto segment = cut(stroke, camera, view, eye.width, eye.height)) {
            segments.push_back(*segment);
        }
    }
    if (segments.empty()) {
        return Ok{};
    }

    if (segments.size() > scene.segmentCapacity) {
        auto description = nvrhi::BufferDesc()
                               .setByteSize(segments.size() * sizeof(Segment))
                               .setStructStride(sizeof(Segment))
                               .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
                               .setDebugName("strokes");
        auto buffer = device.createBuffer(description);
        if (!buffer) {
            return full;
        }

        scene.segments = buffer;
        scene.segmentCapacity = segments.size();
    }
    commands.writeBuffer(scene.segments, segments.data(), segments.size() * sizeof(Segment));

    OverlayPush push{{float(eye.width), float(eye.height)}, camera.projection[2]};

    // Made for this frame, as light's is.
    auto reads = nvrhi::BindingSetDesc()
                     .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(OverlayPush)))
                     .addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, scene.segments))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(1, eye.depth));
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

    // A box of two triangles for each, and the card keeps their order, so later ones go over.
    auto arguments = nvrhi::DrawArguments().setVertexCount(6);
    arguments.setInstanceCount(uint32_t(segments.size()));
    commands.draw(arguments);

    return Ok{};
}

} // namespace orrery::render
