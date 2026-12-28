// HDR (RR2 project; docs: render/post/hdr_pass.h). The scene's colours are the game's: display values (gamma encoded) that light and the additive effects can take over one, which the plain composition cuts off.
//  - the glow: what is near white or over it, blurred over five pictures; their alpha carries the picture's own brightness, blurred the same way (how light or dark the surroundings of a pixel are);
//  - simulated_ps: for any display. The surroundings lift the shadows and hold the lights a little, the glow is added, and the lights bend towards white instead of being cut;
//  - display_ps: for an HDR display. The picture stays as it is up to white; what is over it goes to a second target, in units of the white, for output_ps to add on the display.
// The HUD goes over both as the composition puts it, with its own colours.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/post/hdr_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gWord;       // the picture word; the glow passes: the entry they read
    uint gOriginX;
    uint gOriginY;
    float gValue;     // display_ps: the display's brightest over the white; output_ps: the white in units of 80 nits; up_ps: the weight
};

static const float kGamma = 2.2;
static const float3 kLuma = float3(0.2126, 0.7152, 0.0722);

static const float kGlowFrom = 0.65;        // a display value: what is darker does not glow
static const float kGlowSimulated = 0.13;
static const float kGlowDisplay = 0.05;
static const float kGlowInLight = 0.23;     // what is left of the glow in light surroundings: a white sky does not veil the picture
static const float kSurroundings = 0.55;    // stops of exposure for the darkest and the lightest surroundings, about the middle
static const float kMiddle = 0.42;
static const float kKnee = 0.75;            // where the lights begin to bend
static const float kBend = 1.25;
static const float kContrast = 0.22, kColour = 0.10;   // what the lifted shadows take from the picture, given back
static const float kWhiteBoost = 0.6;       // an HDR display shows a plain white this much brighter, and what is over white in proportion
static const float kOverWhite = 2.5;

float brightest(float3 c) { return max(c.r, max(c.g, c.b)); }
float3 toLight(float3 c) { return pow(max(c, 0.0), kGamma); }
float3 toDisplay(float3 c) { return pow(max(c, 0.0), 1.0 / kGamma); }

// ---- the glow ----
float4 fourTaps(Texture2D<float4> from, float2 position)
{
    uint width, height;
    from.GetDimensions(width, height);
    const float2 texel = 1.0 / float2(width, height);
    const float2 centre = position * 2.0 * texel;
    return 0.25 * (from.SampleLevel(gLinearClamp, centre + float2(-1.0, -1.0) * texel, 0) + from.SampleLevel(gLinearClamp, centre + float2(1.0, -1.0) * texel, 0) +
                   from.SampleLevel(gLinearClamp, centre + float2(-1.0, 1.0) * texel, 0) + from.SampleLevel(gLinearClamp, centre + float2(1.0, 1.0) * texel, 0));
}

float4 bright_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> scene = KAMATA_HEAP(Tex2DFloat4, gHeapBase + gWord);
    const float3 c = clamp(fourTaps(scene, position.xy).rgb, 0.0, 2.0);
    return float4(toLight(c) * smoothstep(kGlowFrom, 1.25, brightest(c)), dot(min(c, 1.0), kLuma));
}

float4 down_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> from = KAMATA_HEAP(Tex2DFloat4, gHeapBase + gWord);
    return fourTaps(from, position.xy);
}

// The next smaller picture over this one: the light added, the brightness of the surroundings taken from the smaller (the pipeline's blend).
float4 up_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> from = KAMATA_HEAP(Tex2DFloat4, gHeapBase + gWord);
    uint width, height;
    from.GetDimensions(width, height);
    const float2 texel = 1.0 / float2(width, height);
    const float2 at = position.xy * 0.5 * texel;
    float4 sum = 0.0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
            sum += from.SampleLevel(gLinearClamp, at + float2(x, y) * texel, 0) * float((2 - abs(x)) * (2 - abs(y))) / 16.0;
    return float4(sum.rgb * gValue, sum.a);
}

// ---- the composition ----
struct Inputs {
    float3 scene;    // display values, not cut at one
    float4 glow;     // light, and the brightness of the surroundings
    float4 hud;      // premultiplied
};
Inputs readInputs(float2 position)
{
    Texture2D<float4> scene = KAMATA_HEAP(Tex2DFloat4, gHeapBase + HDR_SLOT_PICTURE + (gWord & HDR_PICTURE_MASK));
    Texture2D<float4> hud = KAMATA_HEAP(Tex2DFloat4, gHeapBase + HDR_SLOT_HUD);
    Texture2D<float4> glow = KAMATA_HEAP(Tex2DFloat4, gHeapBase + HDR_SLOT_GLOW);
    uint width, height;
    scene.GetDimensions(width, height);
    const int2 at = int2(position) - int2(gOriginX, gOriginY);
    int2 from = at;
    if ((gWord & HDR_FLAG_MIRRORED) != 0) from.x = int(width) - 1 - at.x;
    Inputs i;
    i.scene = max(scene.Load(int3(from, 0)).rgb, 0.0);
    i.glow = glow.SampleLevel(gLinearClamp, (float2(from) + 0.5) / float2(width, height), 0);
    i.hud = hud.Load(int3(at, 0));
    return i;
}

float3 glowOf(Inputs i, float weight) { return i.glow.rgb * weight * lerp(1.0, kGlowInLight, smoothstep(0.15, 0.55, i.glow.a)); }

// Half a step of the 8 bit target, up or down by the pixel's place: a soft glow shows no bands.
float ditherOf(float2 position) { return (frac(52.9829189 * frac(dot(floor(position), float2(0.06711056, 0.00583715)))) - 0.5) / 255.0; }

float4 simulated_ps(float4 position : SV_Position) : SV_Target0
{
    const Inputs i = readInputs(position.xy);
    const float stops = kSurroundings * clamp((kMiddle - i.glow.a) / (1.0 - kMiddle), -1.0, 1.0);
    // The exposure of the surroundings lets go of the pixels that differ from them, so that no halo stands round an edge and black stays black.
    const float own = brightest(i.scene);
    const float hold = saturate(1.0 - abs(own - i.glow.a) * 1.2);
    float3 c = toDisplay(toLight(i.scene) * exp2(stops * hold) + glowOf(i, kGlowSimulated));
    c = max(lerp(dot(c, kLuma).xxx, c, 1.0 + kColour), 0.0);
    const float3 within = saturate(c);
    c += kContrast * (within * within * (3.0 - 2.0 * within) - within);
    // The lights keep their colour as they near white, and the strongest go white, as the cut makes them.
    const float m = brightest(c);
    if (m > kKnee) c = lerp(c * (kKnee + (1.0 - kKnee) * (1.0 - exp(-kBend * (m - kKnee) / (1.0 - kKnee)))) / m, saturate(c), smoothstep(kKnee, 1.25, m));
    if (own > 0.0) c += ditherOf(position.xy);
    return float4(saturate(i.hud.rgb + saturate(c) * (1.0 - i.hud.a)), 1.0);
}

struct DisplayOut {
    float4 picture : SV_Target0;
    float4 light : SV_Target1;   // the light over the picture's, in units of the white; the alpha: the brightness of the picture it belongs to
};
DisplayOut display_ps(float4 position : SV_Position)
{
    const Inputs i = readInputs(position.xy);
    const float3 glow = glowOf(i, kGlowDisplay);
    const float3 base = toLight(saturate(i.scene));
    const float m = brightest(i.scene);
    const float t = smoothstep(0.70, 1.0, m);
    float3 whole = base * (1.0 + kWhiteBoost * t * t + kOverWhite * (pow(max(m, 1.0), kGamma) - 1.0)) + glow;
    const float top = brightest(whole), knee = 0.6 * gValue;
    if (top > knee) whole *= (knee + (gValue - knee) * (1.0 - exp(-(top - knee) / (gValue - knee)))) / top;
    const float3 shown = saturate(toDisplay(base + glow));
    DisplayOut o;
    o.picture = float4(saturate(i.hud.rgb + shown * (1.0 - i.hud.a)), 1.0);
    o.light = float4(max(whole - toLight(shown), 0.0) * (1.0 - i.hud.a), dot(o.picture.rgb, kLuma));
    return o;
}

// The finished picture on an HDR display: linear light with 1.0 at 80 nits (scRGB). What was drawn over the scene after it (the pause menu, the settings) has another brightness than the scene had there, and gets none of its light.
float4 output_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> finished = KAMATA_HEAP(Tex2DFloat4, gHeapBase + HDR_SLOT_FINISHED);
    Texture2D<float4> light = KAMATA_HEAP(Tex2DFloat4, gHeapBase + HDR_SLOT_LIGHT);
    const int3 at = int3(int2(position.xy), 0);
    const float3 picture = finished.Load(at).rgb;
    float3 colour = toLight(picture);
    if (gWord != 0) {
        const float4 over = light.Load(at);
        colour += over.rgb * (1.0 - smoothstep(0.01, 0.06, abs(dot(picture, kLuma) - over.a)));
    }
    return float4(colour * gValue, 1.0);
}
