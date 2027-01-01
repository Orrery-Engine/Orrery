// Puts a line just outside each outlined shape, over a soft dark one, with one triangle over the
// whole picture. The line is the program called line in prototypes/editor/scenery.js, without its
// sweep and its hovering.

#include "picture.slang"

// Pixels of line outside a shape, and of dark ring outside that. The ring keeps the line readable
// on a pale wall, and is this much black.
static const float wide = 2;
static const float ring = 1;
static const float darkness = 0.45;

// The most pixels away that a shape is looked for, which covers the line and the ring.
static const int reach = 3;

// The most outlines that can meet at one pixel. Where more do, the earliest in the list are drawn.
static const uint crowd = 4;

// Matches outlineSamples in eye.h.
static const uint samples = 4;

StructuredBuffer<float4> inks : register(t0);
Texture2DMS<uint> marks : register(t1); // which outline each sample is, counted from 1

[shader("pixel")]
float4 pixel(float4 position : SV_Position) : SV_Target {
    int2 at = int2(position.xy);

    // The outlines whose shapes are near, and how far this pixel's centre is outside each.
    uint found[crowd] = {};
    float away[crowd] = {};
    uint count = 0;

    for (int y = -reach; y <= reach; y++) {
        for (int x = -reach; x <= reach; x++) {
            uint ids[samples];
            for (uint each = 0; each < samples; each++) {
                ids[each] = marks.Load(at + int2(x, y), each);
            }

            for (uint each = 0; each < samples; each++) {
                uint id = ids[each];
                if (id == 0) {
                    continue;
                }

                uint covered = 0;
                for (uint other = 0; other < samples; other++) {
                    covered += ids[other] == id;
                }

                // A pixel a shape covers in part has its edge running through it, that far from
                // its centre.
                float gap = length(float2(x, y)) + 0.5 - float(covered) / samples;

                uint place = 0;
                uint latest = 0;
                while (place < count && found[place] != id) {
                    if (found[place] > found[latest]) {
                        latest = place;
                    }
                    place++;
                }

                if (place < count) {
                    away[place] = min(away[place], gap);
                } else if (count < crowd) {
                    found[count] = id;
                    away[count] = gap;
                    count++;
                } else if (id < found[latest]) {
                    found[latest] = id;
                    away[latest] = gap;
                }
            }
        }
    }

    // Painted from the latest in the list to the earliest, which leaves the earliest on top. paint
    // holds colour already multiplied by how much of the pixel it covers.
    float4 paint = 0;
    uint before = ~0u;
    for (uint turn = 0; turn < count; turn++) {
        uint id = 0;
        float gap = 0;
        for (uint place = 0; place < count; place++) {
            if (found[place] < before && found[place] > id) {
                id = found[place];
                gap = away[place];
            }
        }
        before = id;

        // A line stays off its own shape, and off a shape earlier in the list, or two shapes that
        // meet would have a line each side of the join.
        float open = 0;
        for (uint each = 0; each < samples; each++) {
            uint under = marks.Load(at, each);
            open += under == 0 || under > id ? 1.0 / samples : 0;
        }

        float4 ink = inks[id - 1];
        float dark = saturate(wide + ring + 0.5 - gap) * open * darkness * ink.a;
        float line = saturate(wide + 0.5 - gap) * open * ink.a;
        paint = lerp(paint, float4(0, 0, 0, 1), dark);
        paint = lerp(paint, float4(ink.rgb, 1), line);
    }

    if (paint.a == 0) {
        discard;
    }

    return float4(paint.rgb / paint.a, paint.a);
}
