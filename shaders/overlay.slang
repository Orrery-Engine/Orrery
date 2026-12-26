// Draws each stroke of an overlay over the picture, as a box of two triangles round a line that
// overlay.cpp has already cut to what the camera sees.

// How much of a stroke drawn through shows where something is in front of it.
static const float faint = 1.0 / 3;

// How much farther than the room a stroke has to be to count as hidden, as a share of its distance.
// It's about the card's own rounding: a fifth of a millimetre at 20 m.
static const float depthSlack = 1e-5;

// The same again for how steeply the room's depth runs, in pixels of that slope. A surface seen
// edge on is where the card's rounding shows most.
static const float slopeSlack = 0.0625;

// overlay.cpp fills them.
struct Stroke {
    float4 ends;   // two points in pixels
    float4 colour; // as the picture holds it
    float4 cuts;   // a way into the stroke at each end, or zeros
    float2 depths; // at each end
    float width;   // in pixels
    uint through;
};

struct Push {
    float2 size;  // of the picture, in pixels
    float offset; // what a depth has taken off it, which adding back leaves one over the distance
};

ConstantBuffer<Push> push : register(b0);
StructuredBuffer<Stroke> strokes : register(t0);
Texture2D<float> room : register(t1);

struct Shaded {
    float4 position : SV_Position;
    nointerpolation uint stroke : STROKE;
};

[shader("vertex")]
Shaded vertex(uint index : SV_VertexID, uint instance : SV_InstanceID) {
    // Which end each corner is by, and which side of the line.
    static const float2 corners[6] = {
        float2(0, -1), float2(1, -1), float2(0, 1), float2(0, 1), float2(1, -1), float2(1, 1),
    };
    float2 corner = corners[index];

    Stroke stroke = strokes[instance];
    float2 from = stroke.ends.xy;
    float2 to = stroke.ends.zw;
    float2 along = any(to != from) ? normalize(to - from) : float2(1, 0);
    float2 side = float2(-along.y, along.x);

    // Half the width, and a pixel over for the edge's fade.
    float reach = stroke.width / 2 + 1;
    float2 end = corner.x == 0 ? from - along * reach : to + along * reach;
    float2 pixel = end + side * (corner.y * reach);

    Shaded shaded;
    shaded.position = float4(pixel / push.size * float2(2, -2) + float2(-1, 1), 0, 1);
    shaded.stroke = instance;
    return shaded;
}

// The change in the room's depth from one pixel to the next, from whichever side of this pixel
// changes less, so that the edge of a thing isn't taken for a slope. A side with nothing on it,
// which has a depth of 0, says nothing: on a floor's last row under the sky it'd be the smaller
// change.
float gentler(float before, float here, float after) {
    float back = here - before;
    float on = after - here;
    if (here == 0 || (before == 0 && after == 0)) {
        return 0;
    }
    if (before == 0 || (after != 0 && abs(on) < abs(back))) {
        return on;
    }
    return back;
}

[shader("pixel")]
float4 pixel(Shaded shaded) : SV_Target {
    Stroke stroke = strokes[shaded.stroke];
    float2 from = stroke.ends.xy;
    float2 along = stroke.ends.zw - from;
    float2 centre = shaded.position.xy;

    // By a joint, each pixel is one stroke's or the other's: the first takes what's short of the
    // cut, and the next takes the cut itself and on.
    float2 fromStart = centre - from;
    float2 fromEnd = centre - stroke.ends.zw;
    bool before = dot(fromStart, stroke.cuts.xy) < 0;
    bool after = any(stroke.cuts.zw != 0) && dot(fromEnd, stroke.cuts.zw) <= 0;
    if (before || after) {
        discard;
    }

    // The point of the line nearest this pixel's centre, and how much of the pixel it covers.
    float part = saturate(dot(centre - from, along) / max(dot(along, along), 1e-8));
    float2 nearest = from + along * part;
    float cover = saturate(stroke.width / 2 + 0.5 - distance(centre, nearest));
    if (cover == 0) {
        discard;
    }

    int2 at = int2(centre);
    float here = room.Load(int3(at, 0));
    float2 slope = float2(
        gentler(room.Load(int3(at - int2(1, 0), 0)), here, room.Load(int3(at + int2(1, 0), 0))),
        gentler(room.Load(int3(at - int2(0, 1), 0)), here, room.Load(int3(at + int2(0, 1), 0)))
    );

    // A line that lies on a surface is as deep as the surface under the line, which isn't the
    // surface under this pixel. So the surface is followed from here to there. Depth changes evenly
    // across a flat face, and a greater depth is nearer.
    float depth = lerp(stroke.depths.x, stroke.depths.y, part);
    float there = here + dot(slope, nearest - centre);
    float allowed = depthSlack * (depth + push.offset) + slopeSlack * (abs(slope.x) + abs(slope.y));
    bool hidden = depth < there - allowed;

    if (hidden && stroke.through == 0) {
        discard;
    }

    float alpha = stroke.colour.a * cover * (hidden ? faint : 1);
    return float4(stroke.colour.rgb, alpha);
}
