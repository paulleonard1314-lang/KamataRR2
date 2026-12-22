// RT LIGHTING L4 (docs/status/rt/l4.md): the light that changes every frame, added to the baked or probed light AFTER the scene's pass (KAMATA'S, not the game's: src/render/frontend/rt_lighting_values.h, "the cars' lights").
// The scene's pixel shaders store in the scene pass's fourth target the albedo A of what each pixel shows (its texture, paint and class factor, less what the fog hides; a blended surface by what it covers). This full-screen
// pass finds, for each such pixel, D = the cars' lights (rtCarLights: the strongest few, one shadow ray each) and K = the share of its light the street lamps' shadows from objects leave it (rtLampShadowKeep), and the picture
// becomes picture x K + A x D. (It was picture x (L + D) / L, from a stored light L: exact on a plain surface, but where L was small in one channel, or the pixel was fog or the back of a leaf's clear part, the ratio multiplied
// what was not the surface's.) A pixel whose A is zero (the sky, a decal of the course, a glow) is untouched.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/raytrace/rt_layout.h"
#include "render/raytrace/shaders/rt_dynamic_light.hlsli"
#include "render/raytrace/shaders/rt_depth_normal.hlsli"

cbuffer Root : register(b0)
{
    uint heapBase;      // the ray-tracing set
    uint depthIndex;    // the scene's depth as a texture (heap index)
    uint width;
    uint height;
    float4 inverse0;    // the inverse of the view-projection the depth was drawn with (row matrices)
    float4 inverse1;
    float4 inverse2;
    float4 inverse3;
    float4 cameraAndBias; // xyz: the camera; w: unused
    float4 limits;      // x: the planarity tolerance (relative second difference of an axis's three pixels), y: the light a course pixel has beside the lamps' (rtLampShadowKeep)
    uint4 counts;       // x: the cars' lights in the list, y: the lamps of the grid, z: the albedo target's heap index
    float4 gridOriginCell;
    uint4 gridDim;
};

float4 worldPoint(float2 ndc, float depth)
{
    const float4 p = ndc.x * inverse0 + ndc.y * inverse1 + depth * inverse2 + inverse3;
    return p / p.w;
}

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float3 worldAt(Texture2D<float> depth, int2 pixel, out float d)
{
    d = depth.Load(int3(clamp(pixel, int2(0, 0), int2(width - 1, height - 1)), 0));
    const float2 ndc = float2((float(pixel.x) + 0.5) / float(width) * 2.0 - 1.0, 1.0 - (float(pixel.y) + 0.5) / float(height) * 2.0);
    return worldPoint(ndc, d).xyz;
}

struct Out
{
    float4 colour : SV_Target0;     // rgb: added to the scene's colour; a: what is there is multiplied by it first
    float reactive : SV_Target1;    // added to the reactive mask
};

Out main_ps(float4 position : SV_Position)
{
    Out untouched;
    untouched.colour = float4(0.0, 0.0, 0.0, 1.0);
    untouched.reactive = 0.0;
    const int2 pixel = int2(position.xy);
    Texture2D<float4> albedoTarget = KAMATA_HEAP(Tex2DFloat4, counts.z);
    const float4 stored = albedoTarget.Load(int3(pixel, 0));
    const float3 albedo = stored.rgb;
    const bool tree = stored.a > 0.25;   // (a tree of crossed cards: the pipelines of its materials alone leave an alpha)
    if (max(albedo.r, max(albedo.g, albedo.b)) <= 0.0)
        return untouched;   // the sky, a decal, anything that stored nothing
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, depthIndex);
    float d0, dx0, dx1, dy0, dy1;
    const float3 p = worldAt(depth, pixel, d0);
    if (d0 <= 0.0)
        return untouched;
    if (pixel.x < 1 || pixel.y < 1 || pixel.x >= int(width) - 1 || pixel.y >= int(height) - 1)
        return untouched;
    const float3 px0 = worldAt(depth, pixel + int2(-1, 0), dx0), px1 = worldAt(depth, pixel + int2(1, 0), dx1);
    const float3 py0 = worldAt(depth, pixel + int2(0, -1), dy0), py1 = worldAt(depth, pixel + int2(0, 1), dy1);
    const float3 toCamera = cameraAndBias.xyz - p;
    const float distanceToCamera = length(toCamera);
    float3 n = rtDepthNormal(p, px0, px1, py0, py1, limits.x);
    const float nLength = length(n);
    if (nLength < 1e-12 || !isfinite(nLength))
        return untouched;
    n /= nLength;
    if (dot(n, toCamera) < 0.0)
        n = -n;
    if (tree)
        n = toCamera / max(distanceToCamera, 1e-3);   // one round body: no card is turned to the light more than the one it crosses
    const float keep = counts.y != 0u ? rtLampShadowKeep(heapBase, limits.y, gridOriginCell, gridDim, p, n, n, distanceToCamera) : 1.0;
    float3 added = counts.x != 0u ? albedo * (tree ? RT_TREE_FACING : 1.0) * rtCarLights(heapBase, counts.x, p, n, n, distanceToCamera, tree ? RT_TREE_SHADOW_SKIP : 0.0) : float3(0.0, 0.0, 0.0);
    // A soft shoulder on the brightest channel: a white car a length ahead of the headlights stays a lit white, not a flat one.
    const float brightest = max(added.r, max(added.g, added.b));
    if (brightest > RT_DYNAMIC_KNEE)
    {
        const float room = RT_DYNAMIC_CEILING - RT_DYNAMIC_KNEE;
        added *= (RT_DYNAMIC_KNEE + room * (1.0 - exp(-(brightest - RT_DYNAMIC_KNEE) / room))) / brightest;
    }
    Out o;
    o.colour = float4(added, keep);
    o.reactive = saturate(max((1.0 - keep) * 4.0, brightest * 8.0));   // (the light moves with its car: the temporal resolve must not smear it; where it is too faint to see, the history stays)
    return o;
}
