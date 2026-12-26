// The view's light on the frame round it. The view is the only lamp in the window, so the side of a
// panel that faces it catches what the nearest part of the picture gives off. The picture is shrunk
// into a few squares of linear light, in two steps. The light is worked out at some places along the
// panel's edge, and the face is drawn with those. The arithmetic is that of edges.js in
// prototypes/editor.

struct Push {
    float4 box;    // left, top, width and height in pixels, as all of them are
    float4 view;
    float4 face;   // the panel's own colour, and that of the line round it
    float4 edge;
    float2 reach;  // how far across the picture one pixel goes, where the picture is 2 across
    float2 toward; // the way from the box to the view, one pixel long
    float unit;    // one of the page's distances in the room, in pixels
    float radius;
    float hair;    // the line's thickness
    float across;  // how far over the face the light goes, or down the backdrop under the view. On the
                   // backdrop 0 is for light that doesn't fade.
    float caught;  // how much of the light the face takes at its edge
    float kept;    // how much of it the line there keeps back
    float spilt;   // how much falls on the backdrop beside the view
};

ConstantBuffer<Push> push : register(b0);
Texture2D<float4> picture : register(t0);
SamplerState smoothly : register(s0);

// How many squares the view is shrunk into, which light.cpp has too.
static const int2 squares = int2(16, 9);

// How many times as fine as the squares the view is first shrunk to, each way, which light.cpp has
// too, and how many looks across a pixel of that.
static const int finer = 16;
static const int looks = 4;

// How many places along an edge the light is worked out for.
static const int places = 14;

// How far into the room an edge sees, and the side of the squares that the page adds up, in the
// page's distances. A small number for the first makes the edge a mirror of the nearest square.
static const float sees = 95;
static const float square = 100;

// Dimmer than this a part of the picture gives no light, and a brighter one gives what it has over it.
// Otherwise the wide dark of a room adds up to a lamp of its own, and its brown greys the moonlight.
static const float dark = 0.007;

// The light at which a surface shows half of all it can. The page has 0.04, for a table of its own
// that holds less light than its picture gives off. This and the one above were fitted together, and
// they give the page's colours from the picture itself all along both sides of the sample's view.
static const float half = 0.054;

// The most of its own colour a surface can lose, and how much a weak light's colour is paled.
static const float most = 0.9;
static const float pale = 0.7;

// So little light that it's none, as a colour can't be divided by nothing.
static const float none = 0.000001;

// How far apart the grain can put two pixels of one colour, in steps out of 255. A whole step could
// change a face that no light has.
static const float grainy = 0.98;

// The line is plain again this many times as far from the view as the face is.
static const float longer = 1.4;

// How much of a pixel a rounded box covers.
float cover(float2 at, float4 box, float radius) {
    float2 away = abs(at - box.xy - box.zw / 2) - box.zw / 2 + radius;
    return saturate(0.5 - (length(max(away, 0)) + min(max(away.x, away.y), 0) - radius));
}

// The sRGB curve taken off, as light only adds up without it.
float3 linear(float3 colour) {
    return select(colour <= 0.04045, colour / 12.92, pow((colour + 0.055) / 1.055, 2.4));
}

// One triangle that covers whatever is being drawn into.
[shader("vertex")]
float4 whole(uint index : SV_VertexID) : SV_Position {
    static const float2 corners[3] = {float2(-1, 1), float2(3, 1), float2(-1, -3)};
    return float4(corners[index], 0, 1);
}

// The view made this many times as fine as the squares, in linear light. Each look falls between
// four pixels. What isn't in the picture, or is outside the view's round corners, gives no light, and
// neither does what's too dark. That's settled here and not in the squares, as a square beside the
// window has both moonlight and dark boards in it.
[shader("pixel")]
float4 shrink(float4 position : SV_Position) : SV_Target {
    uint2 size;
    picture.GetDimensions(size.x, size.y);

    float2 side = push.view.zw / (squares * finer);
    float2 corner = push.view.xy + floor(position.xy) * side;
    float3 sum = 0;

    for (int y = 0; y < looks; y++) {
        for (int x = 0; x < looks; x++) {
            float2 at = corner + (float2(x, y) + 0.5) / looks * side;
            // Or a look at the view's edge would see half a pixel of what's beside it.
            at = clamp(at, push.view.xy + 0.5, push.view.xy + push.view.zw - 0.5);

            if (all(at > 0) && all(at < size) && cover(at, push.view, push.radius) == 1) {
                sum += linear(picture.SampleLevel(smoothly, at / size, 0).rgb);
            }
        }
    }

    float3 light = sum / (looks * looks);
    float amount = (light.r + light.g + light.b) / 3;
    return float4(light * max(amount - dark, 0) / max(amount, none), 1);
}

// The light one square gives off. It takes two steps to get here, as a card is slow at a few pixels
// that each look at thousands.
[shader("pixel")]
float4 gather(float4 position : SV_Position) : SV_Target {
    float2 corner = floor(position.xy) * finer;
    float3 sum = 0;

    // Each look is at the corner of four pixels, so all of them count once.
    for (int y = 1; y < finer; y += 2) {
        for (int x = 1; x < finer; x += 2) {
            sum += picture.SampleLevel(smoothly, (corner + float2(x, y)) / (squares * finer), 0).rgb;
        }
    }

    return float4(sum * 4 / (finer * finer), 1);
}

// What reaches a place from every square, as a colour already multiplied by how strongly it shows,
// which is how CSS blends along a gradient.
float4 caught(float2 at) {
    float2 side = push.view.zw / squares;
    float share = side.x * side.y / pow(square * push.unit, 2);
    float3 light = 0;

    for (int y = 0; y < squares.y; y++) {
        for (int x = 0; x < squares.x; x++) {
            float2 way = push.view.xy + (float2(x, y) + 0.5) * side - at;
            float far = dot(way, way) / pow(sees * push.unit, 2);
            light += picture.Load(int3(x, y, 0)).rgb * share / pow(1 + far, 2);
        }
    }

    float amount = (light.r + light.g + light.b) / 3;
    float strength = most * amount / (amount + half);
    float top = max(max(light.r, light.g), max(light.b, none));
    return float4(pow(light / top, pale) * strength, strength);
}

struct Spot {
    float4 position : SV_Position;
    nointerpolation float4 stops[places] : STOPS;
};

// The places run along the side of the box that faces the view.
[shader("vertex")]
Spot box(uint index : SV_VertexID) {
    // A pixel more all round, as an edge between two pixels colours both.
    float2 corner = float2(index & 1, index >> 1);
    float2 at = push.box.xy - 1 + corner * (push.box.zw + 2);

    float2 middle = push.box.xy + push.box.zw / 2;
    float2 along = abs(push.toward.yx);

    Spot spot;
    spot.position = float4(at * push.reach * float2(1, -1) + float2(-1, 1), 0, 1);
    for (int place = 0; place < places; place++) {
        float share = float(place) / (places - 1) - 0.5;
        spot.stops[place] = caught(middle + (push.toward / 2 + along * share) * push.box.zw);
    }
    return spot;
}

// The light level with a pixel, between the two places nearest to it.
float4 beside(Spot spot, float2 at) {
    float2 along = abs(push.toward.yx);
    float down = saturate(dot(at - push.box.xy, along) / dot(push.box.zw, along)) * (places - 1);
    int place = min(int(down), places - 2);
    return lerp(spot.stops[place], spot.stops[place + 1], down - place);
}

// How much of the light the face still takes this far over it, as a share of its reach. The steps
// are look.css's own.
float faded(float far) {
    if (far < 0.22) {
        return lerp(1, 0.52, max(far, 0) / 0.22);
    }
    if (far < 0.5) {
        return lerp(0.52, 0.2, (far - 0.22) / 0.28);
    }
    return lerp(0.2, 0, saturate((far - 0.5) / 0.5));
}

// A number from 0 to 1 for each pixel of the screen, the same in every frame. It's Jorge Jimenez's
// interleaved gradient noise, whose three numbers spread it evenly over any few pixels.
float grain(float2 at) {
    return frac(52.9829189 * frac(dot(floor(at), float2(0.06711056, 0.00583715))));
}

[shader("pixel")]
float4 face(Spot spot) : SV_Target {
    float2 at = spot.position.xy;
    float4 light = beside(spot, at);

    float2 middle = push.box.xy + push.box.zw / 2;
    float far = dot(middle + push.toward * push.box.zw / 2 - at, push.toward);

    // From the bottom up: the plain line, the light, and the plain line again as it gets further
    // from the view.
    float3 under = push.edge.rgb * (1 - light.a) + light.rgb;
    float plain = lerp(push.kept, 1, saturate(far / (push.across * longer)));
    under = lerp(under, push.edge.rgb, plain);

    // The face over them, thinned where the light lands.
    float thin = push.caught * faded((far - push.hair) / push.across);
    float4 inside = float4(push.box.xy + push.hair, push.box.zw - 2 * push.hair);
    float inner = cover(at, inside, push.radius - push.hair);
    float3 colour = lerp(under, push.face.rgb, (1 - thin) * inner);

    // The light fades by less than a step of a colour over several pixels, which shows as bands.
    // Grain hides them.
    if (thin > 0) {
        colour += (grain(at) - 0.5) * grainy / 255 * inner;
    }

    return float4(colour, cover(at, push.box, push.radius));
}

// The light on the backdrop, which stops at the view's round corners.
[shader("pixel")]
float4 spill(Spot spot) : SV_Target {
    float2 at = spot.position.xy;
    float4 light = beside(spot, at);
    float outside = 1 - cover(at, push.view, push.radius);
    float within = cover(at, push.box, 0);

    float far = at.y - push.view.y - push.view.w;
    float left = push.across > 0 ? faded(far / push.across) : 1;

    return float4(light.rgb / max(light.a, none), light.a * push.spilt * left * outside * within);
}
