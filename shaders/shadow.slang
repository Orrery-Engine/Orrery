// One CSS box-shadow: a soft shadow round a rounded box, a line round it, or light on an inner
// edge.

struct Push {
    float4 box;    // left, top, width and height in pixels, as all of them are
    float4 cast;   // the box that throws the shadow, which has been moved and grown
    float4 colour;
    float2 reach;  // how far across the picture one pixel goes, where the picture is 2 across
    float radius;
    float castRadius;
    float sigma;   // the blur's standard deviation
    float inside;  // 1 for a shadow that falls inside the box
};

ConstantBuffer<Push> push : register(b0);

// How many strips a shadow is summed in from top to bottom.
static const int strips = 16;

// Past this many standard deviations there's nothing left to see.
static const float far = 3;

static const float tau = 6.2831853;

[shader("vertex")]
float4 vertex(uint index : SV_VertexID) : SV_Position {
    // A shadow inside stops at the box, and one outside goes on until the blur gives out. Either
    // takes a pixel more all round, as an edge between two pixels colours both.
    float4 area = push.inside > 0 ? push.box : push.cast;
    float more = push.inside > 0 ? 1 : far * push.sigma + 1;

    float2 corner = float2(index & 1, index >> 1);
    float2 at = area.xy - more + corner * (area.zw + 2 * more);
    return float4(at * push.reach * float2(1, -1) + float2(-1, 1), 0, 1);
}

// How much of a pixel a rounded box covers.
float cover(float2 at, float4 box, float radius) {
    float2 away = abs(at - box.xy - box.zw / 2) - box.zw / 2 + radius;
    return saturate(0.5 - (length(max(away, 0)) + min(max(away.x, away.y), 0) - radius));
}

// The error function, which is what a sharp edge becomes under a blur, to three decimals.
float2 erf(float2 x) {
    float2 a = abs(x);
    float2 r = 1 + (0.278393 + (0.230389 + 0.078108 * a * a) * a) * a;
    r *= r;
    return sign(x) * (1 - 1 / (r * r));
}

// How dark the blurred box is at a pixel. Along x a blurred edge has an exact answer. Along y it's
// summed in strips, which is how the round corners come in.
float soft(float2 at) {
    if (push.sigma < 0.01) {
        return cover(at, push.cast, push.castRadius);
    }

    float2 extent = push.cast.zw / 2;
    float2 middle = at - push.cast.xy - extent;
    float low = clamp(-far * push.sigma, middle.y - extent.y, middle.y + extent.y);
    float high = clamp(far * push.sigma, middle.y - extent.y, middle.y + extent.y);
    float tall = (high - low) / strips;
    float sum = 0;

    for (int index = 0; index < strips; index++) {
        float y = low + tall * (index + 0.5);
        float into = min(extent.y - push.castRadius - abs(middle.y - y), 0);
        float round = sqrt(max(0, push.castRadius * push.castRadius - into * into));
        float half = extent.x - push.castRadius + round;

        float2 ends = 0.5 + 0.5 * erf((middle.x + float2(-half, half)) * sqrt(0.5) / push.sigma);
        float weight = exp(-y * y / (2 * push.sigma * push.sigma)) / (sqrt(tau) * push.sigma);
        sum += (ends.y - ends.x) * weight * tall;
    }

    return sum;
}

[shader("pixel")]
float4 pixel(float4 position : SV_Position) : SV_Target {
    float2 at = position.xy;
    float own = cover(at, push.box, push.radius);

    // A shadow outside leaves the box itself alone, as the box can be see-through.
    float shown = push.inside > 0 ? own * (1 - soft(at)) : soft(at) * (1 - own);
    return float4(push.colour.rgb, push.colour.a * shown);
}
